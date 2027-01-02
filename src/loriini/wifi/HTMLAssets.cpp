#include "loriini/wifi/HTMLAssets.h"

#ifdef LORIINI_WIFI

// name, product
const char htmlTop[] PROGMEM = R"=====(
<!doctype html>
<html lang="en" data-theme="dark">
  <head>
    <meta charset="utf-8">
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <meta name="color-scheme" content="light dark" />
    <link rel="icon" type="image/svg+xml" href="logo.svg" />
    <link rel="stylesheet" href="style.css" />
    <title>%s - %s</title>
)=====";

// Plain text, not a template: the rest of <head>
const char htmlTopScript[] PROGMEM = R"=====(
    <script>
      document.addEventListener("DOMContentLoaded", function() {
        // Plain POST forms; pages with their own submit handling use forms without a method
        var form = document.querySelector("form[method]");
        if (!form) return;
        form.addEventListener("submit", function (event) {
          var data = this;
          var submit = data.querySelector("button[type='submit']");
          var label = submit.innerHTML;
          var d = data.getAttribute("delay");
          submit.setAttribute("aria-busy", true);
          submit.setAttribute("disabled", "");
          submit.innerHTML = "";
          fetch(data.getAttribute("action"), {
            method: data.getAttribute("method"),
            body: new FormData(data)
          }).then(function (res) {
              return res.text().then(function (text) {
                if (res.status >= 400) {
                  alert("Not saved: " + text);
                  submit.removeAttribute("aria-busy");
                  submit.removeAttribute("disabled");
                  submit.innerHTML = label;
                  throw null;
                }
                return text;
              });
            })
            .then(function (data) {
              console.log("Server response: " + data);
              setTimeout(function () {
                console.log("Reloading page after " + d + " ms");
                location.reload(true);
              }, d);
            })
            .catch((e) => {
              if (e === null) return; // rejected by the device, form left as is
              console.error(e);
              location.reload(true);
            });
          event.preventDefault();
        });
      });
    </script>
  </head>
)=====";

// SSID, signal %, MQTT status (HTML, may be empty), uptime h, m, s, name, product, the modules' menu
// items (HTML), menu items after Device (HTML)
const char htmlHeader[] PROGMEM = R"=====(
  <body>
    <header class="container">
      <span>🛜 %s <b>%i%%</b> ▪ </span>
      %s
      <span>⌛<b>%02d:%02d:%02d</b></span>
      <nav>
        <ul><li>
          <hgroup>
            <h2><a href="."><img src="logo.svg" alt="" width="40" height="40"> %s</a></h2>
            <p>%s</p>
          </hgroup>
        </li></ul>
        <ul><li>
          <details class="dropdown">
            <summary>⚙️</summary>
            <ul dir="rtl">
              %s
              <li><a href="wifi">WiFi 🛜</a></li>
              <li><a href="device">Device 📟</a></li>
              %s
            </ul>
          </details>
      </li></ul>
      </nav>
    </header>
    <main class="container">
)=====";

// product name, "v" or nothing, firmware version, base version
const char htmlBottom[] PROGMEM = R"=====(
    </main>
    <footer class="container">
      <small>%s %s%s ▪ Built with LoriiniBase v%s</small>
)=====";

// Plain text, not a template: the rest of the page. The logo is in the page so that it takes no request of
// its own, and shows without internet (setup access point) too
const char htmlBottomLogo[] PROGMEM = R"=====(
      <small>▪ <a href="https://jaisor.net" target="_blank" rel="noopener noreferrer" style="white-space:nowrap">
        <svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 272.666 60.702" fill="#f59e0b" aria-hidden="true" style="height:1.5em;width:auto;vertical-align:middle">
          <path fill-rule="evenodd" d="M88.883,30.351 L71.36,0 L36.313,0 L18.79,30.351 L36.313,60.702 L71.36,60.702 Z M78.369,30.351 L66.103,9.106 L41.57,9.106 L29.304,30.351 L41.57,51.597 L66.103,51.597 Z M39.818,6.07 L67.855,6.07 L70.483,1.518 L37.19,1.518 Z M39.818,54.632 L67.855,54.632 L70.483,59.184 L37.19,59.184 Z"/>
          <polygon points="9.971 30.351 20.592 11.956 15.762 3.591 0 30.893 15.458 57.667 20.6 48.761 9.971 30.351"/>
          <polygon points="92.157 57.667 107.616 30.893 91.853 3.591 87.024 11.956 97.644 30.351 87.015 48.761 92.157 57.667"/>
          <polygon points="53.837 16.333 67.855 16.333 67.855 19.837 64.35 23.342 64.35 37.36 67.855 40.865 67.855 44.37 64.35 44.37 60.846 40.865 46.827 40.865 43.323 44.37 39.818 44.37 39.818 30.351 46.827 30.351 46.827 37.36 60.846 37.36 60.846 23.342 53.837 23.342 53.837 16.333"/>
          <polygon points="65.227 24.218 65.227 36.484 67.855 39.113 67.855 21.59 65.227 24.218"/>
          <polygon points="59.97 41.741 47.261 41.741 44.632 44.37 62.598 44.37 59.97 41.741"/>
          <path d="M113.805,44.37v-12.882h6.882v6.036h12.955v-12.697h-6.183v-6.883h13.028v26.426h-26.683,0Z"/>
          <path d="M164.001,44.37v-9.569h-12.955v9.569h-6.882v-12.882l13.544-13.544h13.139v26.426h-6.846ZM164.001,24.827h-3.46l-3.091,3.091h6.551v-3.091h0Z"/>
          <path d="M174.522,44.37v-26.426h6.883v26.426h-6.883Z"/>
          <path d="M185.082,44.37v-6.846h19.875v-2.834h-12.771l-7.104-6.846v-9.9h23.481v6.883h-16.599v3.018h12.771l7.103,6.846v9.68h-26.757.001Z"/>
          <path d="M215.515,44.37v-26.426h26.72v26.426h-26.72ZM235.352,24.827h-12.955v12.697h12.955v-12.697Z"/>
          <path d="M266.152,44.37l-9.459-9.569h-3.901v9.569h-6.883v-26.426h26.757v9.9l-6.662,6.44,3.202,3.239h3.459v6.846h-6.514.001ZM265.784,24.9h-12.992v3.018h12.992v-3.018Z"/>
        </svg>
        jaisor.net</a></small>
    </footer>
  </body>
</html>
)=====";

// state, network label, SSID, IP, RSSI, signal %, local time, uptime d h m s, more time rows (HTML),
// system rows (HTML)
const char htmlMain[] PROGMEM = R"=====(
      <h3>Status</h3>
      <fieldset>
        <legend><strong>🛜 Network</strong></legend>
        <label>State <kbd>%s</kbd></label>
        <br/>
        <label>%s <kbd>%s</kbd></label>
        <br/>
        <label>IP address <kbd>%s</kbd></label>
        <br/>
        <label>Signal <kbd>%d dBm</kbd> <kbd>%d%%</kbd></label>
      </fieldset>
      <fieldset>
        <legend><strong>🕒 Time</strong></legend>
        <label>Local time <kbd>%s</kbd></label>
        <br/>
        <label>Uptime <kbd>%ud %02u:%02u:%02u</kbd></label>
        %s
      </fieldset>
      <fieldset>
        <legend><strong>📟 System</strong></legend>
        %s
      </fieldset>
)=====";

// After the modules' status sections
const char htmlMainFooter[] PROGMEM = R"=====(
      <p><small>JSON: <a href="api">/api</a> (status), <a href="config">/config</a> (settings)</small></p>
)=====";

// SSID, power field (the wifiPower setting's label and drop-down)
const char htmlWifi[] PROGMEM = R"=====(
      <h3>WiFi Settings</h3>
      <form method='POST' action='wifi' enctype='application/x-www-form-urlencoded' delay='10000'>
        <fieldset>
          <label>
            Networks nearby
            <select id='nets' disabled><option value=''>Scanning...</option></select>
            <sub><small><span id='scanNote'>Pick one, or type the name below</span> <a href='#' id='rescan'>Scan again</a></small></sub>
          </label>
          <label>
            Access point name (SSID)
            <input type='text' id='ssid' name='ssid' value='%s' maxlength='32' autocomplete='off' required>
          </label>
          <label>WPA2 password
            <input type='password' id='pass' name='password' minlength='8' maxlength='63' autocomplete='off'>
            <sub><small>Leave it empty for an open network</small></sub>
          </label>
          <label>
            <input type='checkbox' role='switch' id='showPass'>
            Show password
          </label>
          %s
        </fieldset>
        <button type='submit' value='Submit'>Connect...</button>
      </form>
)=====";

// Plain text, not a template
const char htmlWifiScript[] PROGMEM = R"=====(
      <script>
        (function () {
          var nets = document.getElementById('nets'), ssid = document.getElementById('ssid'),
            pass = document.getElementById('pass'), note = document.getElementById('scanNote'), polls = 0, timer;
          function bars(rssi) {
            var n = rssi >= -55 ? 4 : rssi >= -67 ? 3 : rssi >= -78 ? 2 : 1;
            return '\u2582\u2584\u2586\u2588'.slice(0, n);
          }
          function match() {
            nets.value = ssid.value;
            if (nets.selectedIndex < 0) { nets.selectedIndex = 0; }
          }
          function fill(list) {
            nets.textContent = '';
            nets.add(new Option(list.length ? 'Choose a network (' + list.length + ' found)' : 'No networks found', ''));
            list.forEach(function (n) {
              var o = new Option(n.ssid + ' \u00b7 ' + bars(n.rssi) + ' ' + n.rssi + ' dBm' + (n.open ? ' \u00b7 open' : ''), n.ssid);
              o.setAttribute('data-open', n.open ? '1' : '');
              nets.add(o);
            });
            nets.disabled = !list.length;
            match();
          }
          function load(refresh) {
            clearTimeout(timer);
            fetch('wifi/scan' + (refresh ? '?refresh=1' : ''), { cache: 'no-store' })
              .then(function (r) { return r.json(); })
              .then(function (d) {
                if (d.networks.length || !d.scanning) { fill(d.networks); }
                if (d.scanning && ++polls < 20) {
                  note.textContent = 'Scanning...';
                  timer = setTimeout(load, 1500);
                } else {
                  polls = 0;
                  note.textContent = 'Pick one, or type the name below';
                }
              })
              .catch(function () { note.textContent = 'Scan failed'; polls = 0; });
          }
          // A network picked from the list needs a password unless it's open; one typed in may be either
          nets.addEventListener('change', function () {
            if (!nets.value) { return; }
            ssid.value = nets.value;
            var open = nets.options[nets.selectedIndex].getAttribute('data-open') === '1';
            pass.required = !open;
            if (!open) { pass.focus(); }
          });
          ssid.addEventListener('input', function () { match(); pass.required = false; });
          document.getElementById('rescan').addEventListener('click', function (e) {
            e.preventDefault();
            polls = 0;
            load(true);
          });
          // No name: not sent with the form
          document.getElementById('showPass').addEventListener('change', function () {
            pass.type = this.checked ? 'text' : 'password';
          });
          load(false);
        })();
      </script>
)=====";

// board, chip model, revision, memory (HTML), MAC, base version; then the modules' fieldsets, the settings
// form (htmlSettingsForm, the fieldsets, htmlSettingsFormEnd) and htmlDeviceBottom
const char htmlDeviceTop[] PROGMEM = R"=====(
      <h3>Device Settings</h3>
      <fieldset>
        <legend><strong>🔩 Hardware</strong></legend>
        <label>Board <kbd>%s</kbd></label>
        <br/>
        <label>Chip <kbd>%s</kbd> rev <kbd>%u</kbd></label>
        <br/>
        <label>%s</label>
        <br/>
        <label>MAC address <kbd>%s</kbd></label>
        <br/>
        <label>Loriini Base <kbd>%s</kbd></label>
      </fieldset>
)=====";

// page path; the settings' fieldsets follow, then htmlSettingsFormEnd. The Device page's and the modules' pages'
const char htmlSettingsForm[] PROGMEM = R"=====(
      <form method='POST' action='%s' enctype='application/x-www-form-urlencoded' delay='500'>
)=====";

// Plain text, not a template
const char htmlSettingsFormEnd[] PROGMEM = R"=====(
        <button type='submit' value='Submit'>Save</button>
      </form>
)=====";

// export file name
const char htmlDeviceBottom[] PROGMEM = R"=====(
      <h3>Backup</h3>
      <fieldset>
        <legend><strong>💾 Configuration file</strong></legend>
        <p><small>All settings as JSON. Passwords are never exported.</small></p>
        <a href='config' download='%s.json' role='button' class='secondary'>Export</a>
)=====";

// Plain text, not a template
const char htmlDeviceScript[] PROGMEM = R"=====(
        <br/><br/>
        <label>
          Import from file
          <input type='file' id='importFile' accept='.json,application/json'>
        </label>
        <label>
          <input type='checkbox' id='importWifi'>
          Also import the WiFi network (SSID and power)
        </label>
        <button type='button' id='importButton'>Import and reboot...</button>
        <small id='importStatus'></small>
      </fieldset>
      <h3>Maintenance</h3>
      <fieldset>
        <button type='button' class='secondary' id='rebootButton'>Reboot</button>
        <button type='button' class='contrast' id='resetButton'>Factory reset...</button>
      </fieldset>
      <script>
        function post(url, confirmText) {
          if (confirmText && !confirm(confirmText)) return;
          fetch(url, { method: 'POST' }).finally(function () {
            setTimeout(function () { location.href = '.'; }, 8000);
          });
        }
        document.getElementById('rebootButton').addEventListener('click', function () { post('reboot'); });
        document.getElementById('resetButton').addEventListener('click', function () {
          post('factory_reset', 'Erase all settings, including WiFi, and reboot into setup mode?');
        });
        document.getElementById('importButton').addEventListener('click', function () {
          var button = this;
          var status = document.getElementById('importStatus');
          var file = document.getElementById('importFile').files[0];
          if (!file) {
            status.textContent = 'Choose a configuration file first';
            return;
          }
          file.text().then(function (text) {
            var config = JSON.parse(text);
            if (!config || typeof config !== 'object' || Array.isArray(config)) {
              throw new Error('not a configuration object');
            }
            if (!document.getElementById('importWifi').checked) {
              ['wifiSsid', 'wifiPassword', 'wifiPower'].forEach(function (k) { delete config[k]; });
            }
            button.setAttribute('aria-busy', 'true');
            button.disabled = true;
            status.textContent = '';
            return fetch('config', {
              method: 'POST',
              headers: { 'Content-Type': 'application/json' },
              body: JSON.stringify(config)
            });
          }).then(function (res) {
            return res.text().then(function (text) {
              if (!res.ok) throw new Error(text);
              status.textContent = 'Imported, rebooting...';
              setTimeout(function () { location.reload(); }, 10000);
            });
          }).catch(function (e) {
            status.textContent = 'Import failed: ' + e.message;
            button.removeAttribute('aria-busy');
            button.disabled = false;
          });
        });
      </script>
)=====";

#ifdef LORIINI_MQTT
// status icon, status text; the settings' fields follow, then htmlMqttBottom
const char htmlMqttTop[] PROGMEM = R"=====(
      <h3>MQTT and Home Assistant</h3>
      <fieldset>
        <legend><strong>📡 Connection</strong></legend>
        <label>Status %s <kbd>%s</kbd></label>
      </fieldset>
      <form method='POST' action='mqtt' enctype='application/x-www-form-urlencoded' delay='1500'>
        <fieldset>
)=====";

// full base topic x5, discovery prefix, discovery node
const char htmlMqttBottom[] PROGMEM = R"=====(
        </fieldset>
        <button type='submit' value='Submit'>Save and reconnect</button>
      </form>
      <h3>Topics</h3>
      <fieldset>
        <p><small>
          <code>%s/availability</code> online / offline<br/>
          <code>%s/json</code> device: IP, signal, battery, memory (every minute)<br/>
          <code>%s/config</code> configuration JSON in, the same fields as the backup file (WiFi changes reboot)<br/>
          <code>%s/command/...</code> commands the gadget takes (its README)<br/>
          <code>%s/...</code> what the gadget publishes (its README)<br/>
          Discovery: <code>%s/&lt;component&gt;/%s/&lt;entity&gt;/config</code>
        </small></p>
      </fieldset>
)=====";
#endif

#endif
