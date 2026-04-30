'use strict';

// ── Constants ─────────────────────────────────────────────────────────────────
var POLL_MS = 5000;

var KEY_STATUS        = 0;
var KEY_PROGRESS      = 1;
var KEY_NOZZLE_TEMP   = 2;
var KEY_NOZZLE_TARGET = 3;
var KEY_BED_TEMP      = 4;
var KEY_BED_TARGET    = 5;
var KEY_COMMAND       = 6;
var KEY_JOB_NAME      = 7;
var KEY_ERROR         = 8;

var CMD_PAUSE   = 0;
var CMD_RESUME  = 1;
var CMD_STOP    = 2;
var CMD_REFRESH = 3;

// ── State ─────────────────────────────────────────────────────────────────────
var machineIp = '';
var authToken = '';
var pollTimer = null;

// ── HTTP helper ───────────────────────────────────────────────────────────────
function request(method, path, body, callback) {
    if (!machineIp) {
        callback(null, 'IP not set — open app settings');
        return;
    }

    var url = 'http://' + machineIp + path;
    if (method === 'GET' && authToken) {
        url += (path.indexOf('?') >= 0 ? '&' : '?') + 'token=' + encodeURIComponent(authToken);
    }

    var xhr = new XMLHttpRequest();
    xhr.open(method, url, true);
    xhr.timeout = 8000;
    xhr.setRequestHeader('Content-Type', 'application/json');
    if (authToken && method !== 'GET') {
        xhr.setRequestHeader('x-sm-auth-token', authToken);
    }

    xhr.onload = function () {
        if (xhr.status >= 200 && xhr.status < 300) {
            try { callback(JSON.parse(xhr.responseText), null); }
            catch (e) { callback(null, 'Parse error'); }
        } else {
            callback(null, 'HTTP ' + xhr.status);
        }
    };
    xhr.onerror   = function () { callback(null, 'Network error'); };
    xhr.ontimeout = function () { callback(null, 'Timeout');       };

    xhr.send(body ? JSON.stringify(body) : null);
}

// ── Snapmaker API ─────────────────────────────────────────────────────────────
function connect(callback) {
    request('POST', '/api/v1/connect', { token: authToken || '' }, function (data, err) {
        if (err) { callback(null, err); return; }
        if (data && data.token) {
            authToken = data.token;
            localStorage.setItem('snapmaker_token', authToken);
        }
        callback(data, null);
    });
}

function fetchStatus() {
    request('GET', '/api/v1/status', null, function (data, err) {
        if (err) { sendToWatch({ error: err.substring(0, 48) }); return; }
        if (!data) { sendToWatch({ error: 'Empty response' }); return; }

        var status = (data.status || data.machineStatus || 'UNKNOWN').toUpperCase();

        var progress    = Math.round(data.progress || data.completionPercent || 0);
        var nozzleTemp  = Math.round(data.heatTemperature   || data.nozzleTemperature || data.toolTemperature || 0);
        var nozzleTgt   = Math.round(data.targetTemperature || data.nozzleTargetTemperature || 0);
        var bedTemp     = Math.round(data.heatBedTemperature || data.bedTemperature || 0);
        var bedTgt      = Math.round(data.targetBedTemperature || data.bedTargetTemperature || 0);

        var jobName = data.fileName || data.currentFile || data.jobName || '';
        jobName = jobName.split('/').pop().split('\\').pop();
        if (!jobName) jobName = status === 'IDLE' ? 'No active job' : 'Unknown';
        if (jobName.length > 30) jobName = jobName.substring(0, 27) + '...';

        sendToWatch({
            status:      status,
            progress:    progress,
            nozzleTemp:  nozzleTemp,
            nozzleTgt:   nozzleTgt,
            bedTemp:     bedTemp,
            bedTgt:      bedTgt,
            jobName:     jobName
        });
    });
}

function apiCommand(path, callback) {
    request('POST', path, {}, function (data, err) {
        callback(err);
    });
}

// ── Watch messaging ───────────────────────────────────────────────────────────
function sendToWatch(d) {
    var msg = {};
    if (d.error        !== undefined) msg[KEY_ERROR]         = d.error;
    if (d.status       !== undefined) msg[KEY_STATUS]        = d.status;
    if (d.progress     !== undefined) msg[KEY_PROGRESS]      = d.progress;
    if (d.nozzleTemp   !== undefined) msg[KEY_NOZZLE_TEMP]   = d.nozzleTemp;
    if (d.nozzleTgt    !== undefined) msg[KEY_NOZZLE_TARGET] = d.nozzleTgt;
    if (d.bedTemp      !== undefined) msg[KEY_BED_TEMP]      = d.bedTemp;
    if (d.bedTgt       !== undefined) msg[KEY_BED_TARGET]    = d.bedTgt;
    if (d.jobName      !== undefined) msg[KEY_JOB_NAME]      = d.jobName;

    Pebble.sendAppMessage(msg,
        function ()  { /* ok */ },
        function (e) { console.log('sendAppMessage failed: ' + JSON.stringify(e)); }
    );
}

// ── Polling ───────────────────────────────────────────────────────────────────
function startPolling() {
    stopPolling();
    fetchStatus();
    pollTimer = setInterval(fetchStatus, POLL_MS);
}

function stopPolling() {
    if (pollTimer !== null) { clearInterval(pollTimer); pollTimer = null; }
}

function reconnectAndPoll() {
    connect(function (data, err) {
        if (err) {
            sendToWatch({ error: 'Connect: ' + err.substring(0, 32) });
        } else {
            startPolling();
        }
    });
}

// ── Pebble events ─────────────────────────────────────────────────────────────
Pebble.addEventListener('ready', function () {
    machineIp = localStorage.getItem('snapmaker_ip')    || '';
    authToken = localStorage.getItem('snapmaker_token') || '';

    if (machineIp) {
        reconnectAndPoll();
    } else {
        sendToWatch({ status: 'NOT SET UP', error: 'Open app settings' });
    }
});

Pebble.addEventListener('appmessage', function (e) {
    var cmd = e.payload[KEY_COMMAND];

    if (cmd === CMD_REFRESH) {
        fetchStatus();
    } else if (cmd === CMD_PAUSE) {
        apiCommand('/api/v1/pause',  function (err) { if (!err) fetchStatus(); });
    } else if (cmd === CMD_RESUME) {
        apiCommand('/api/v1/resume', function (err) { if (!err) fetchStatus(); });
    } else if (cmd === CMD_STOP) {
        apiCommand('/api/v1/cancel', function (err) { if (!err) fetchStatus(); });
    }
});

// Config page (opens on long-press back / app settings in Pebble app)
Pebble.addEventListener('showConfiguration', function () {
    // GitHub Pages URL for the config page in this repo
    Pebble.openURL(
        'https://kbaker827.github.io/snapmaker-u1-pebble/config/'
    );
});

Pebble.addEventListener('webviewclosed', function (e) {
    if (!e.response) return;
    try {
        var cfg = JSON.parse(decodeURIComponent(e.response));
        if (cfg.ip) {
            machineIp = cfg.ip.trim();
            localStorage.setItem('snapmaker_ip', machineIp);
        }
        if (cfg.token !== undefined) {
            authToken = cfg.token.trim();
            localStorage.setItem('snapmaker_token', authToken);
        }
        reconnectAndPoll();
    } catch (ex) {
        console.log('Config parse error: ' + ex);
    }
});
