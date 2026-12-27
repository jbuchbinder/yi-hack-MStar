//! tailnetd - minimal Tailscale forwarder for the yi-hack-MStar camera.
//!
//! Joins the camera to a tailnet using the tailscale-rs userspace networking
//! stack (no `/dev/net/tun`, no root privileges, no kernel modules) and
//! forwards a fixed set of TCP ports from the tailnet to the same ports on
//! 127.0.0.1, where the camera's web server and RTSP server listen.
//!
//! The binary is meant to run from the SD card (`/tmp/sd/yi-hack/bin/tailnetd`)
//! under the supervisor loop in `/home/yi-hack/script/tailnet.sh`; it is not
//! part of the flash image.

use std::error::Error;
use std::net::{Ipv4Addr, SocketAddr};
use std::path::PathBuf;
use std::time::Duration;

use tailscale::netstack::{TcpListener, TcpStream as TailnetStream};
use tailscale::{AuthState, Config, Device};
use tokio::io::{AsyncWriteExt, copy};
use tokio::net::TcpStream;
use tokio::task::spawn;
use tracing_subscriber::filter::LevelFilter;

const DEFAULT_PORTS: &str = "80,554";
const DEFAULT_KEY_FILE: &str = "tsrs_keys.json";
const VERSION: &str = env!("CARGO_PKG_VERSION");

const USAGE: &str = "\
tailnetd - forward tailnet TCP ports to localhost (yi-hack camera)

Usage: tailnetd [OPTIONS]

Options:
  -c, --key-file <PATH>    Node key state file (created if missing)
                           [default: tsrs_keys.json]
  -k, --auth-key <KEY>     Auth key used to link the node on first start
                           (env: TS_AUTH_KEY)
  -H, --hostname <NAME>    Hostname to request on the tailnet
      --control-url <URL>  Coordination server URL (env: TS_CONTROL_URL)
  -p, --ports <LIST>       Comma separated TCP ports to forward from the
                           tailnet to 127.0.0.1:<port> [default: 80,554]
  -h, --help               Print this help
  -V, --version            Print version
";

struct Args {
    key_file: PathBuf,
    auth_key: Option<String>,
    hostname: Option<String>,
    control_url: Option<String>,
    ports: Vec<u16>,
}

fn parse_ports(spec: &str) -> Result<Vec<u16>, String> {
    let mut ports = Vec::new();
    for item in spec.split(',') {
        let item = item.trim();
        if item.is_empty() {
            continue;
        }
        let port: u16 = item
            .parse()
            .map_err(|_| format!("invalid port {item:?} in --ports"))?;
        if port == 0 {
            return Err("port 0 is not allowed in --ports".to_string());
        }
        if !ports.contains(&port) {
            ports.push(port);
        }
    }
    if ports.is_empty() {
        return Err("--ports must list at least one TCP port".to_string());
    }
    Ok(ports)
}

fn parse_args<I: Iterator<Item = String>>(mut it: I) -> Result<Option<Args>, String> {
    let mut key_file = PathBuf::from(DEFAULT_KEY_FILE);
    let mut auth_key = std::env::var("TS_AUTH_KEY").ok().filter(|s| !s.is_empty());
    let mut hostname: Option<String> = None;
    let mut control_url = std::env::var("TS_CONTROL_URL").ok().filter(|s| !s.is_empty());
    let mut ports_spec = DEFAULT_PORTS.to_string();

    while let Some(arg) = it.next() {
        let mut value = |name: &str| -> Result<String, String> {
            it.next().ok_or_else(|| format!("missing value for {name}"))
        };
        match arg.as_str() {
            "-h" | "--help" => return Ok(None),
            "-V" | "--version" => {
                println!("tailnetd {VERSION}");
                std::process::exit(0);
            }
            "-c" | "--key-file" => key_file = PathBuf::from(value("--key-file")?),
            "-k" | "--auth-key" => {
                auth_key = Some(value("--auth-key")?);
            }
            "-H" | "--hostname" => {
                hostname = Some(value("--hostname")?);
            }
            "--control-url" => {
                control_url = Some(value("--control-url")?);
            }
            "-p" | "--ports" => {
                ports_spec = value("--ports")?;
            }
            other => {
                if let Some(v) = other.strip_prefix("--key-file=") {
                    key_file = PathBuf::from(v);
                } else if let Some(v) = other.strip_prefix("--auth-key=") {
                    auth_key = Some(v.to_string());
                } else if let Some(v) = other.strip_prefix("--hostname=") {
                    hostname = Some(v.to_string());
                } else if let Some(v) = other.strip_prefix("--control-url=") {
                    control_url = Some(v.to_string());
                } else if let Some(v) = other.strip_prefix("--ports=") {
                    ports_spec = v.to_string();
                } else {
                    return Err(format!("unknown argument {other:?}"));
                }
            }
        }
    }

    Ok(Some(Args {
        key_file,
        auth_key,
        hostname,
        control_url,
        ports: parse_ports(&ports_spec)?,
    }))
}

async fn forward(conn: TailnetStream, port: u16) {
    let remote = conn.remote_addr();
    let local = match TcpStream::connect((Ipv4Addr::LOCALHOST, port)).await {
        Ok(s) => s,
        Err(e) => {
            tracing::error!(%remote, port, error = %e, "local connect failed");
            return;
        }
    };
    tracing::debug!(%remote, port, "forwarding");
    let (mut lr, mut lw) = local.into_split();
    let (mut cr, mut cw) = tokio::io::split(conn);
    let up = spawn(async move {
        let _ = copy(&mut cr, &mut lw).await;
        let _ = lw.shutdown().await;
    });
    let down = spawn(async move {
        let _ = copy(&mut lr, &mut cw).await;
        let _ = cw.shutdown().await;
    });
    let _ = up.await;
    let _ = down.await;
    tracing::debug!(%remote, port, "connection closed");
}

async fn serve(listener: TcpListener, port: u16) {
    loop {
        match listener.accept().await {
            Ok(conn) => {
                spawn(forward(conn, port));
            }
            Err(e) => {
                tracing::error!(port, error = %e, "accept failed");
                tokio::time::sleep(Duration::from_secs(1)).await;
            }
        }
    }
}

/// Report the interactive login URL when the node is not linked yet.
async fn report_auth_state(dev: &Device) {
    match tokio::time::timeout(Duration::from_secs(30), dev.is_authorized()).await {
        Ok(Ok(AuthState::NotAuthorized(url))) => {
            tracing::warn!(%url, "node not linked: open this URL in a browser to link the tailnet");
        }
        Ok(Ok(AuthState::Authorized)) => {}
        Ok(Err(e)) => tracing::debug!(error = %e, "auth state query failed"),
        Err(_) => tracing::debug!("auth state query timed out"),
    }
}

#[tokio::main(flavor = "multi_thread")]
async fn main() -> Result<(), Box<dyn Error>> {
    let args = match parse_args(std::env::args().skip(1)) {
        Ok(Some(a)) => a,
        Ok(None) => {
            print!("{USAGE}");
            return Ok(());
        }
        Err(e) => {
            eprintln!("tailnetd: {e}\n\n{USAGE}");
            std::process::exit(2);
        }
    };

    tracing_subscriber::fmt()
        .with_env_filter(
            tracing_subscriber::EnvFilter::builder()
                .with_default_directive(LevelFilter::INFO.into())
                .from_env_lossy(),
        )
        .init();

    tracing::info!(version = VERSION, "starting tailnetd");

    let mut config = Config::default_with_key_file(&args.key_file).await?;
    config.client_name = Some("tailnetd".to_string());
    if args.hostname.is_some() {
        config.requested_hostname = args.hostname.clone();
    }
    if let Some(url) = args.control_url.clone() {
        config.control_server_url = url.parse()?;
    }

    let dev = std::sync::Arc::new(Device::new(&config, args.auth_key.clone()).await?);

    // The tailnet address is assigned once the node is authorized; this waits
    // for the netmap. The control runner logs the login URL while waiting.
    let ip = dev.ipv4_addr().await?;
    tracing::info!(%ip, "tailnet node up");

    let auth_dev = std::sync::Arc::clone(&dev);
    spawn(async move {
        report_auth_state(&auth_dev).await;
    });

    let mut tasks = Vec::new();
    for port in &args.ports {
        let addr: SocketAddr = (ip, *port).into();
        let listener = dev.tcp_listen(addr).await?;
        tracing::info!(%addr, "listening: tailnet -> 127.0.0.1:{port}");
        tasks.push(spawn(serve(listener, *port)));
    }

    // Keep the device alive while the listeners serve; if every listener task
    // exits the process leaves with an error so the supervisor restarts it.
    for t in tasks {
        let _ = t.await;
    }
    Err("tailnet listeners stopped".into())
}
