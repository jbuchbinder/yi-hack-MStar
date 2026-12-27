var APP = APP || {};

APP.tailnet = (function($) {

    function init() {
        registerEventHandler();
        loadConfigs();
        loadStatus();
    }

    function registerEventHandler() {
        $(document).on("click", '#button-save-tailnet', function(e) {
            saveConfigs();
        });
    }

    function loadConfigs() {
        var loadingElem = $('#loading-tailnet-status');
        loadingElem.text("Loading...");

        $.ajax({
            type: "GET",
            url: 'cgi-bin/get_configs.sh?conf=tailnet',
            dataType: "json",
            success: function(response) {
                loadingElem.fadeOut(500);

                $.each(response, function(key, state) {
                    if (key == "TAILNET_ENABLE") {
                        $('input[type="checkbox"][data-key="' + key + '"]').prop('checked', state === 'yes');
                    } else if (key.indexOf("TAILNET_") === 0) {
                        $('input[type="text"][data-key="' + key + '"]').prop('value', state);
                    }
                });
            },
            error: function(response) {
                console.log('error', response);
            }
        });
    }

    function loadStatus() {
        $.ajax({
            type: "GET",
            url: 'cgi-bin/tailnet.sh?status=1',
            dataType: "json",
            success: function(response) {
                if (!response || response.error !== "false") {
                    $('#tailnet-status').text("Status unavailable");
                    return;
                }
                var bin = (response.installed === "yes") ? "found on SD" : "missing on SD";
                var proc = (response.running === "yes") ? "running" : "not running";
                var service = (response.enabled === "yes") ? "enabled" : "disabled";
                $('#tailnet-status').text("Binary: " + bin + " - Process: " + proc + " - Service: " + service);
            },
            error: function(response) {
                $('#tailnet-status').text("Status unavailable");
                console.log('error', response);
            }
        });
    }

    function saveConfigs() {
        var saveStatusElem = $('#save-tailnet-status');
        var configs = {};

        saveStatusElem.text("Saving...");

        configs["TAILNET_ENABLE"] = $('input[type="checkbox"][data-key="TAILNET_ENABLE"]').prop('checked') ? 'yes' : 'no';
        configs["TAILNET_AUTH_KEY"] = $('input[type="text"][data-key="TAILNET_AUTH_KEY"]').prop('value');
        configs["TAILNET_HOSTNAME"] = $('input[type="text"][data-key="TAILNET_HOSTNAME"]').prop('value');
        configs["TAILNET_PORTS"] = $('input[type="text"][data-key="TAILNET_PORTS"]').prop('value');

        $.ajax({
            type: "POST",
            url: 'cgi-bin/set_configs.sh?conf=tailnet',
            data: JSON.stringify(configs),
            dataType: "json",
            success: function(response) {
                if (response && response.error === "false")
                    saveStatusElem.text("Saved. Reboot the camera to apply.");
                else
                    saveStatusElem.text("Not saved, generic error.");
            },
            error: function(response) {
                saveStatusElem.text("Error while saving");
                console.log('error', response);
            }
        });
    }

    return {
        init: init
    };

})(jQuery);
