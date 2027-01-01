(() => {
  'use strict';

  const LANG = window.__LW_LANG__ || 'en';
  const I18N = window.__LW_I18N__ || {};
  const nf0 = new Intl.NumberFormat(LANG, { maximumFractionDigits: 0 });
  const nf3 = new Intl.NumberFormat(LANG, { minimumFractionDigits: 3, maximumFractionDigits: 3 });
  const dtf = new Intl.DateTimeFormat(LANG, { dateStyle: 'short', timeStyle: 'medium' });
  const timeOnlyFmt = new Intl.DateTimeFormat(LANG, { timeStyle: 'medium' });

  const t = (key, vars = {}) => {
    let s = I18N[key] || key;
    for (const [k, v] of Object.entries(vars)) s = s.replace(`{${k}}`, String(v));
    return s;
  };

  const $ = (id) => document.getElementById(id);

  function applyI18n() {
    document.documentElement.lang = LANG;
    document.querySelectorAll('[data-i18n]').forEach((el) => {
      el.textContent = t(el.getAttribute('data-i18n'));
    });
  }

  function showBanner(msg, isErr = false) {
    const b = $('banner');
    b.textContent = msg;
    b.className = 'banner' + (isErr ? ' err' : '');
    b.hidden = false;
    clearTimeout(showBanner._t);
    showBanner._t = setTimeout(() => { b.hidden = true; }, 5000);
  }

  function fmtUptime(sec) {
    const d = Math.floor(sec / 86400);
    const h = Math.floor((sec % 86400) / 3600);
    const m = Math.floor((sec % 3600) / 60);
    return (d > 0 ? `${d}d ` : '') + `${h}h ${m}m`;
  }

  function fmtTimestamp(iso, uptimeSec) {
    if (!iso) return `up ${fmtUptime(uptimeSec || 0)}`;
    const dt = new Date(iso);
    return Number.isNaN(dt.getTime()) ? iso : dtf.format(dt);
  }

  function getAuthToken() {
    try { return sessionStorage.getItem('lw_auth_token') || ''; } catch (_) { return ''; }
  }
  function setAuthToken(tok) {
    try {
      if (tok) sessionStorage.setItem('lw_auth_token', tok);
      else sessionStorage.removeItem('lw_auth_token');
    } catch (_) {}
  }

  let isLocked = false;
  let lastNodeId = 'lumiwatt';
  let lastDeviceIp = location.hostname || 'lumiwatt.local';
  let statusTimer = null;
  let statusInFlight = false;

  function setLocked(locked) {
    isLocked = locked;
    $('lock-screen').hidden = !locked;
    const tabsEl = document.querySelector('.tabs');
    if (tabsEl) tabsEl.hidden = locked;
    document.querySelectorAll('.view').forEach((v) => {
      if (locked) v.classList.remove('active');
    });
    if (locked) {
      clearTimeout(statusTimer);
      $('lock-error').hidden = true;
      $('lock-pin-input').value = '';
      $('lock-pin-input').focus();
    } else {
      const activeTab = document.querySelector('.tab.active');
      const target = activeTab ? activeTab.dataset.tab : 'dashboard';
      $(`view-${target}`).classList.add('active');
    }
  }

  async function api(path, opts = {}) {
    const headers = Object.assign({}, opts.headers || {});
    const tok = getAuthToken();
    if (tok) headers['X-LumiWatt-Token'] = tok;
    const res = await fetch(path, Object.assign({}, opts, { headers }));
    const data = await res.json().catch(() => ({}));
    if (res.status === 401 && path !== '/api/auth/login') {
      setAuthToken('');
      setLocked(true);
      throw new Error(data.errorKey ? t(data.errorKey) : `HTTP ${res.status}`);
    }
    if (!res.ok) throw new Error(data.errorKey ? t(data.errorKey) : `HTTP ${res.status}`);
    return data;
  }

  // Tabs
  document.querySelectorAll('.tab[data-tab]').forEach((btn) => {
    btn.addEventListener('click', () => {
      document.querySelectorAll('.tab[data-tab]').forEach((b) => b.classList.remove('active'));
      document.querySelectorAll('.view').forEach((v) => v.classList.remove('active'));
      btn.classList.add('active');
      $(`view-${btn.dataset.tab}`).classList.add('active');
      if (btn.dataset.tab === 'logs') loadLogs();
      if (btn.dataset.tab === 'settings') loadConfig();
    });
  });

  $('btn-lock').addEventListener('click', async () => {
    await api('/api/auth/logout', { method: 'POST' }).catch(() => {});
    setAuthToken('');
    setLocked(true);
  });

  $('lock-form').addEventListener('submit', async (e) => {
    e.preventDefault();
    if (!e.target.checkValidity()) {
      const first = e.target.querySelector(':invalid');
      if (first) first.focus();
      return;
    }
    const errEl = $('lock-error');
    errEl.hidden = true;
    try {
      const res = await api('/api/auth/login', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ pin: $('lock-pin-input').value })
      });
      if (res.token) {
        setAuthToken(res.token);
        $('btn-lock').hidden = false;
      }
      setLocked(false);
      scheduleStatusPoll(0);
    } catch (err) {
      errEl.textContent = err.message;
      errEl.hidden = false;
      $('lock-pin-input').select();
    }
  });

  let timeSyncedOnce = false;
  let caps = { tls: true, ota: true, maxUploadBytes: 0 };
  let otaBusy = false;
  let uiRefreshSec = 1;
  const UI_REFRESH_OPTIONS = [1, 2, 5, 10];
  const MQTT_INTERVAL_PRESETS = ['1', '2', '5', '10', '15', '30', '60', '300'];

  function yamlEsc(str) {
    return String(str ?? '').replace(/\\/g, '\\\\').replace(/"/g, '\\"');
  }

  async function copyText(text) {
    if (navigator.clipboard && window.isSecureContext) {
      try {
        await navigator.clipboard.writeText(text);
        return true;
      } catch (_) {}
    }
    const ta = document.createElement('textarea');
    ta.value = text;
    ta.setAttribute('readonly', '');
    ta.style.position = 'fixed';
    ta.style.opacity = '0';
    document.body.appendChild(ta);
    ta.select();
    let ok = false;
    try {
      ok = document.execCommand('copy');
    } catch (_) {
      ok = false;
    }
    document.body.removeChild(ta);
    return ok;
  }

  function generateHaYaml() {
    const mode = $('ha-yaml-mode').value || 'mqtt';
    const name = ($('cfg-deviceName').value || 'LumiWatt').trim();
    const baseTopic = ($('cfg-mqttBaseTopic').value || 'lumiwatt').trim();
    const intervalSec = Math.max(1, Number($('cfg-mqttIntervalSec').value) || 2);
    const hideExport = $('cfg-hideExportInUi').checked;
    const pinOn = $('cfg-webPinEnabled').checked;
    $('ha-yaml-rest-pin-warn').hidden = !(mode === 'rest' && pinOn);

    if (mode === 'rest') {
      const lines = [
        '# Home Assistant configuration.yaml (REST API)',
        'rest:',
        `  - resource: "http://${yamlEsc(lastDeviceIp)}/api/status"`,
        `    scan_interval: ${intervalSec}`,
        '    sensor:',
        `      - name: "${yamlEsc(name)} Power"`,
        `        unique_id: "${yamlEsc(lastNodeId)}_rest_power"`,
        '        value_template: "{{ value_json.meter.powerW if value_json.meter.powerW is number else none }}"',
        '        unit_of_measurement: "W"',
        '        device_class: power',
        '        state_class: measurement',
        '        suggested_display_precision: 0',
        `      - name: "${yamlEsc(name)} Import"`,
        `        unique_id: "${yamlEsc(lastNodeId)}_rest_import"`,
        '        value_template: "{{ value_json.meter.importKwh if value_json.meter.importKwh is number else none }}"',
        '        unit_of_measurement: "kWh"',
        '        device_class: energy',
        '        state_class: total_increasing',
        '        suggested_display_precision: 3'
      ];
      if (!hideExport) {
        lines.push(
          `      - name: "${yamlEsc(name)} Export"`,
          `        unique_id: "${yamlEsc(lastNodeId)}_rest_export"`,
          '        value_template: "{{ value_json.meter.exportKwh if value_json.meter.exportKwh is number else none }}"',
          '        unit_of_measurement: "kWh"',
          '        device_class: energy',
          '        state_class: total_increasing',
          '        suggested_display_precision: 3'
        );
      }
      return lines.join('\n');
    }

    const lines = [
      '# Home Assistant configuration.yaml (manual MQTT — only if Auto-Discovery is off)',
      'mqtt:',
      '  sensor:',
      `    - name: "${yamlEsc(name)} Power"`,
      `      unique_id: "${yamlEsc(lastNodeId)}_manual_power"`,
      `      state_topic: "${yamlEsc(baseTopic)}/state"`,
      `      availability_topic: "${yamlEsc(baseTopic)}/status"`,
      '      value_template: "{{ value_json.powerW if value_json.powerW is number else none }}"',
      '      unit_of_measurement: "W"',
      '      device_class: power',
      '      state_class: measurement',
      '      suggested_display_precision: 0',
      `    - name: "${yamlEsc(name)} Import"`,
      `      unique_id: "${yamlEsc(lastNodeId)}_manual_import"`,
      `      state_topic: "${yamlEsc(baseTopic)}/state"`,
      `      availability_topic: "${yamlEsc(baseTopic)}/status"`,
      '      value_template: "{{ value_json.importKwh if value_json.importKwh is number else none }}"',
      '      unit_of_measurement: "kWh"',
      '      device_class: energy',
      '      state_class: total_increasing',
      '      suggested_display_precision: 3'
    ];
    if (!hideExport) {
      lines.push(
        `    - name: "${yamlEsc(name)} Export"`,
        `      unique_id: "${yamlEsc(lastNodeId)}_manual_export"`,
        `      state_topic: "${yamlEsc(baseTopic)}/state"`,
        `      availability_topic: "${yamlEsc(baseTopic)}/status"`,
        '      value_template: "{{ value_json.exportKwh if value_json.exportKwh is number else none }}"',
        '      unit_of_measurement: "kWh"',
        '      device_class: energy',
        '      state_class: total_increasing',
        '      suggested_display_precision: 3'
      );
    }
    return lines.join('\n');
  }

  function refreshHaYaml() {
    $('ha-yaml-editor').value = generateHaYaml();
  }

  try {
    const saved = Number(localStorage.getItem('lw_ui_refresh_sec'));
    if (UI_REFRESH_OPTIONS.includes(saved)) uiRefreshSec = saved;
  } catch (_) {}

  function syncMqttIntervalUi(sec) {
    const s = String(sec ?? 2);
    const presetEl = $('cfg-mqttIntervalPreset');
    const inputEl = $('cfg-mqttIntervalSec');
    const wrapEl = $('mqtt-interval-custom-wrap');
    if (MQTT_INTERVAL_PRESETS.includes(s)) {
      presetEl.value = s;
      inputEl.value = s;
      wrapEl.hidden = true;
    } else {
      presetEl.value = 'custom';
      inputEl.value = String(sec || 2);
      wrapEl.hidden = false;
    }
  }

  function applyCapabilities() {
    if (!caps.tls) {
      $('cfg-mqttTlsEnabled').checked = false;
      $('cfg-mqttTlsEnabled').disabled = true;
      $('mqtt-tls-fields').hidden = true;
      $('mqtt-tls-unsupported').hidden = false;
    } else {
      $('cfg-mqttTlsEnabled').disabled = false;
      $('mqtt-tls-unsupported').hidden = true;
    }
    if (!caps.ota) {
      ['cfg-otaMode', 'cfg-otaTargetLang', 'btn-ota-check', 'btn-ota-install', 'ota-file', 'btn-ota-upload'].forEach((id) => {
        const el = $(id);
        if (el) el.disabled = true;
      });
      $('ota-unsupported').hidden = false;
      $('ota-manual-card').hidden = true;
    } else {
      ['cfg-otaMode', 'cfg-otaTargetLang', 'btn-ota-check', 'btn-ota-install', 'ota-file', 'btn-ota-upload'].forEach((id) => {
        const el = $(id);
        if (el) el.disabled = false;
      });
      $('ota-unsupported').hidden = true;
      $('ota-manual-card').hidden = false;
    }
  }

  async function loadStatus() {
    if (statusInFlight || otaBusy) return;
    statusInFlight = true;
    try {
      const s = await api('/api/status');
      $('device-title').textContent = s.deviceName || t('app.title');
      document.title = s.deviceName || t('app.title');
      if (s.nodeId) lastNodeId = s.nodeId;
      if (s.wifi && s.wifi.ip && s.wifi.ip !== '0.0.0.0') lastDeviceIp = s.wifi.ip;
      $('btn-lock').hidden = !s.webPinEnabled;
      if (s.capabilities) {
        caps = {
          tls: s.capabilities.tls !== false,
          ota: s.capabilities.ota !== false,
          maxUploadBytes: Number(s.capabilities.maxUploadBytes || 0)
        };
        applyCapabilities();
      }

      // Offline NTP fallback: sync browser UTC epoch once if device has no clock yet
      if (!s.timestamp && !timeSyncedOnce) {
        timeSyncedOnce = true;
        api('/api/system/time', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ epoch: Math.floor(Date.now() / 1000) })
        }).catch(() => {});
      }

      const m = s.meter || {};
      $('st-meter').className = 'status-card ' + (m.validFrames > 0 ? (m.pinOrInfLikelyInactive ? 'warn' : 'ok') : 'warn');
      $('st-meter-val').textContent = m.protocol ? m.protocol.toUpperCase() : '—';
      $('st-meter-sub').textContent = m.ageSec >= 0 ? t('status.last_frame', { sec: nf0.format(m.ageSec) }) : t('status.no_frame');
      $('pin-warning').hidden = !m.pinOrInfLikelyInactive;

      const w = s.wifi || {};
      $('st-wifi').className = 'status-card ' + (w.connected ? 'ok' : (w.apActive ? 'warn' : 'err'));
      $('st-wifi-val').textContent = w.connected ? (w.ssid || t('common.connected')) : (w.apActive ? t('status.ap_active') : t('common.disconnected'));
      $('st-wifi-sub').textContent = w.connected ? `${w.ip || ''} · ${t('status.rssi', { dbm: w.rssi })}` : (w.apIp || '');

      const mq = s.mqtt || {};
      $('st-mqtt').className = 'status-card ' + (!mq.enabled ? '' : (mq.connected ? 'ok' : 'err'));
      $('st-mqtt-val').textContent = !mq.enabled ? t('common.disabled') : (mq.connected ? t('common.connected') : t('common.disconnected'));
      const tlsText = mq.tls ? t('status.tls_on') : t('status.tls_off');
      if (!mq.enabled) {
        $('st-mqtt-sub').textContent = '';
      } else if (!mq.connected && mq.lastErrorKey) {
        $('st-mqtt-sub').textContent = t(mq.lastErrorKey);
      } else {
        $('st-mqtt-sub').textContent = mq.intervalSec
          ? `${t('status.interval_short', { sec: nf0.format(mq.intervalSec) })} · ${tlsText}`
          : tlsText;
      }
      const haBadge = $('ha-status-badge');
      if (haBadge) {
        if (!mq.enabled) {
          haBadge.textContent = t('common.disabled');
          haBadge.className = 'badge';
        } else if (mq.connected && mq.discoveryPublished) {
          haBadge.textContent = t('settings.ha.status_connected');
          haBadge.className = 'badge import';
        } else if (mq.connected) {
          haBadge.textContent = t('settings.ha.status_mqtt_only');
          haBadge.className = 'badge export';
        } else {
          haBadge.textContent = mq.lastErrorKey ? t(mq.lastErrorKey) : t('settings.ha.status_disconnected');
          haBadge.className = 'badge err';
        }
      }

      $('st-sys').className = 'status-card ok';
      $('st-sys-val').textContent = `v${s.version || '?'}`;
      $('st-sys-sub').textContent = `${s.hardware ? s.hardware + ' · ' : ''}${fmtUptime(s.uptimeSec || 0)} · ${nf0.format(Math.round((s.freeHeap || 0) / 1024))} KB`;

      if (m.hasPower) {
        $('live-power').textContent = nf0.format(m.powerW);
        const dir = $('live-power-dir');
        dir.textContent = m.powerW < 0 ? t('dashboard.power_export') : t('dashboard.power_import');
        dir.className = 'badge ' + (m.powerW < 0 ? 'export' : 'import');
      } else {
        $('live-power').textContent = '—';
        $('live-power-dir').textContent = '—';
        $('live-power-dir').className = 'badge';
      }

      $('total-import').textContent = m.hasImport ? nf3.format(m.importKwh) : '—';
      $('total-export').textContent = m.hasExport ? nf3.format(m.exportKwh) : '—';
      $('export-card').hidden = !!s.hideExportInUi;

      const pinInfo = s.pin || {};
      const pinStatus = $('pin-status');
      const pinBtn = document.querySelector('#pin-form button[type="submit"]');
      if (pinInfo.state === 'sending') {
        pinStatus.textContent = t('settings.pin.status_sending');
        pinStatus.hidden = false;
        if (pinBtn) pinBtn.disabled = true;
      } else if (pinInfo.state === 'verifying') {
        pinStatus.textContent = t('settings.pin.status_verifying');
        pinStatus.hidden = false;
        if (pinBtn) pinBtn.disabled = true;
      } else {
        if (pinBtn) pinBtn.disabled = false;
        if (pinInfo.result === 'ok') {
          pinStatus.textContent = t('settings.pin.status_ok');
          pinStatus.hidden = false;
        } else if (pinInfo.result === 'failed') {
          pinStatus.textContent = t('settings.pin.status_failed');
          pinStatus.hidden = false;
        } else {
          pinStatus.hidden = true;
        }
      }
      $('live-updated').textContent = t('dashboard.live_updated', { time: timeOnlyFmt.format(new Date()) });
    } catch (err) {
      showBanner(err.message, true);
    } finally {
      statusInFlight = false;
    }
  }

  function scheduleStatusPoll(delayMs = uiRefreshSec * 1000) {
    clearTimeout(statusTimer);
    if (document.hidden || isLocked) return;
    statusTimer = setTimeout(async () => {
      await loadStatus();
      scheduleStatusPoll();
    }, delayMs);
  }

  document.addEventListener('visibilitychange', () => {
    if (document.hidden || isLocked) {
      clearTimeout(statusTimer);
    } else {
      scheduleStatusPoll(0);
    }
  });

  $('ui-refresh-sec').addEventListener('change', (e) => {
    const val = Number(e.target.value);
    if (UI_REFRESH_OPTIONS.includes(val)) {
      uiRefreshSec = val;
      try { localStorage.setItem('lw_ui_refresh_sec', String(val)); } catch (_) {}
      scheduleStatusPoll(0);
    }
  });

  $('cfg-mqttIntervalPreset').addEventListener('change', (e) => {
    const val = e.target.value;
    const inputEl = $('cfg-mqttIntervalSec');
    const wrapEl = $('mqtt-interval-custom-wrap');
    if (val === 'custom') {
      wrapEl.hidden = false;
      inputEl.focus();
    } else {
      wrapEl.hidden = true;
      inputEl.value = val;
    }
    refreshHaYaml();
  });

  $('cfg-webPinEnabled').addEventListener('change', () => {
    const on = $('cfg-webPinEnabled').checked;
    $('web-pin-fields').hidden = !on;
    if (!on) $('cfg-webPin').value = '';
    refreshHaYaml();
  });

  $('ha-yaml-mode').addEventListener('change', () => refreshHaYaml());
  $('btn-ha-yaml-copy').addEventListener('click', async () => {
    const ok = await copyText($('ha-yaml-editor').value);
    showBanner(ok ? t('common.copied') : t('common.copy_failed'), !ok);
  });
  $('btn-ha-yaml-download').addEventListener('click', () => {
    const blob = new Blob([$('ha-yaml-editor').value + '\n'], { type: 'text/yaml;charset=utf-8' });
    const a = document.createElement('a');
    a.href = URL.createObjectURL(blob);
    a.download = 'lumiwatt-homeassistant.yaml';
    a.click();
    URL.revokeObjectURL(a.href);
  });

  ['cfg-deviceName', 'cfg-mqttBaseTopic', 'cfg-mqttIntervalSec', 'cfg-hideExportInUi'].forEach((id) => {
    $(id).addEventListener('input', () => refreshHaYaml());
    $(id).addEventListener('change', () => refreshHaYaml());
  });

  $('btn-ha-connect').addEventListener('click', async () => {
    const btn = $('btn-ha-connect');
    const msg = $('ha-connect-msg');
    btn.disabled = true;
    msg.textContent = t('common.loading');
    try {
      const res = await api('/api/ha/connect', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({
          mqttHost: $('cfg-mqttHost').value.trim(),
          mqttPort: Number($('cfg-mqttPort').value) || 1883,
          mqttUser: $('cfg-mqttUser').value,
          mqttPass: $('cfg-mqttPass').value,
          mqttBaseTopic: $('cfg-mqttBaseTopic').value.trim(),
          mqttIntervalSec: Number($('cfg-mqttIntervalSec').value) || 2,
          mqttRetain: $('cfg-mqttRetain').checked,
          haDiscoveryEnabled: true,
          haDiscoveryPrefix: $('cfg-haDiscoveryPrefix').value.trim(),
          hideExportInUi: $('cfg-hideExportInUi').checked,
          mqttTlsEnabled: caps.tls ? $('cfg-mqttTlsEnabled').checked : false,
          mqttTlsInsecure: $('cfg-mqttTlsInsecure').checked,
          mqttTlsFingerprint: $('cfg-mqttTlsFingerprint').value.trim(),
          mqttCaCert: $('cfg-mqttCaCert').value.trim()
        })
      });
      $('cfg-mqttEnabled').checked = true;
      $('cfg-haDiscoveryEnabled').checked = res.haDiscoveryEnabled !== false;
      if (res.mqttHost) $('cfg-mqttHost').value = res.mqttHost;
      if (res.mqttPort) $('cfg-mqttPort').value = res.mqttPort;
      if (res.mqttBaseTopic) $('cfg-mqttBaseTopic').value = res.mqttBaseTopic;
      if (res.haDiscoveryPrefix) $('cfg-haDiscoveryPrefix').value = res.haDiscoveryPrefix;
      if (res.nodeId) lastNodeId = res.nodeId;
      $('cfg-mqttPass').value = '';
      refreshHaYaml();
      if (res.connected && res.discoveryPublished) {
        msg.textContent = t('settings.ha.connect_ok');
        showBanner(t('settings.ha.connect_ok'));
      } else if (res.connected) {
        msg.textContent = t('settings.ha.status_mqtt_only');
        showBanner(t('settings.ha.status_mqtt_only'));
      } else {
        const baseErr = res.errorKey ? t(res.errorKey) : t('settings.ha.connect_saved_offline');
        const rcSuffix = (typeof res.mqttRc === 'number' && res.mqttRc !== 0) ? ` (rc=${res.mqttRc})` : '';
        const errText = baseErr + rcSuffix;
        msg.textContent = errText;
        showBanner(errText, true);
      }
      await loadStatus();
    } catch (err) {
      msg.textContent = err.message;
      showBanner(err.message, true);
    } finally {
      btn.disabled = false;
    }
  });

  // Logs & IR Raw Capture
  let lastLogsText = '';
  async function loadLogs() {
    try {
      const data = await api('/api/logs');
      $('reset-reason').textContent = data.resetReason || '—';
      const maxLvl = Number($('log-filter').value);
      const lines = (data.entries || [])
        .filter((e) => e.levelNum <= maxLvl)
        .map((e) => `[${fmtTimestamp(e.timestamp, e.uptimeSec)}] [${e.level}] [${e.module}] ${e.msg}`);
      lastLogsText = lines.join('\n');
      $('log-output').textContent = lastLogsText || t('logs.empty');
    } catch (err) {
      showBanner(err.message, true);
    }
  }
  $('log-filter').addEventListener('change', loadLogs);
  $('btn-refresh-logs').addEventListener('click', loadLogs);
  $('btn-export-logs').addEventListener('click', () => {
    const content = `LumiWatt Diagnostic Log\nLang: ${LANG}\nReset: ${$('reset-reason').textContent}\nExported (UTC): ${new Date().toISOString()}\n\n${lastLogsText}\n`;
    const blob = new Blob([content], { type: 'text/plain;charset=utf-8' });
    const a = document.createElement('a');
    a.href = URL.createObjectURL(blob);
    a.download = `lumiwatt-log-${new Date().toISOString().slice(0, 10)}.txt`;
    a.click();
    URL.revokeObjectURL(a.href);
  });

  $('btn-ir-capture').addEventListener('click', async () => {
    $('ir-raw-output').textContent = t('logs.ir_capture_running');
    try {
      const res = await api('/api/debug/ir-raw?start=1');
      if (res.capturing) {
        setTimeout(async () => {
          const done = await api('/api/debug/ir-raw');
          $('ir-raw-output').textContent = done.bytes > 0 ? `HEX:\n${done.hex}\n\nASCII:\n${done.ascii}` : t('logs.ir_capture_empty');
        }, 5400);
      } else {
        $('ir-raw-output').textContent = res.bytes > 0 ? `HEX:\n${res.hex}\n\nASCII:\n${res.ascii}` : t('logs.ir_capture_empty');
      }
    } catch (err) {
      showBanner(err.message, true);
    }
  });
  $('btn-ir-copy').addEventListener('click', async () => {
    const ok = await copyText($('ir-raw-output').textContent);
    showBanner(ok ? t('common.copied') : t('common.copy_failed'), !ok);
  });

  // Settings
  function updatePinHint() {
    const id = $('cfg-meterProfileId').value;
    $('pin-hint').textContent = id === 'iskra_mt631' ? t('pin.hint.iskra_mt631') : t('pin.hint.generic');
  }
  $('cfg-meterProfileId').addEventListener('change', updatePinHint);
  $('cfg-wifiStaticIp').addEventListener('change', () => { $('static-ip-fields').hidden = !$('cfg-wifiStaticIp').checked; });
  $('cfg-mqttTlsEnabled').addEventListener('change', () => { $('mqtt-tls-fields').hidden = !$('cfg-mqttTlsEnabled').checked; });

  async function loadConfig() {
    try {
      const c = await api('/api/config');
      const setVal = (id, v) => { const el = $(id); if (el) el.value = v ?? ''; };
      const setChk = (id, v) => { const el = $(id); if (el) el.checked = !!v; };
      setVal('cfg-deviceName', c.deviceName);
      setChk('cfg-webPinEnabled', c.webPinEnabled);
      $('web-pin-fields').hidden = !c.webPinEnabled;
      setVal('cfg-webPin', '');
      $('web-pin-default-note').hidden = !c.webPinIsDefault;
      setVal('cfg-wifiSsid', c.wifiSsid);
      setVal('cfg-wifiPass', '');
      setChk('cfg-wifiStaticIp', c.wifiStaticIp);
      $('static-ip-fields').hidden = !c.wifiStaticIp;
      setVal('cfg-ip', c.ip);
      setVal('cfg-gateway', c.gateway);
      setVal('cfg-subnet', c.subnet);
      setVal('cfg-dns', c.dns);
      setVal('cfg-apSsid', c.apSsid);
      setVal('cfg-apPass', '');
      setVal('cfg-meterProfileId', c.meterProfileId);
      setChk('cfg-hideExportInUi', c.hideExportInUi);
      setVal('cfg-customProtocol', String(c.customProtocol ?? 0));
      setVal('cfg-customBaud', c.customBaud);
      setVal('cfg-obisImport', c.obisImport);
      setVal('cfg-obisExport', c.obisExport);
      setVal('cfg-obisPower', c.obisPower);
      setChk('cfg-irTxInvert', c.irTxInvert);
      setChk('cfg-mqttEnabled', c.mqttEnabled);
      setVal('cfg-mqttHost', c.mqttHost);
      setVal('cfg-mqttPort', c.mqttPort);
      setVal('cfg-mqttUser', c.mqttUser);
      setVal('cfg-mqttPass', '');
      setVal('cfg-mqttBaseTopic', c.mqttBaseTopic);
      syncMqttIntervalUi(c.mqttIntervalSec);
      setChk('cfg-mqttRetain', c.mqttRetain);
      setChk('cfg-haDiscoveryEnabled', c.haDiscoveryEnabled);
      setVal('cfg-haDiscoveryPrefix', c.haDiscoveryPrefix);
      setChk('cfg-mqttTlsEnabled', c.mqttTlsEnabled);
      $('mqtt-tls-fields').hidden = !c.mqttTlsEnabled;
      setChk('cfg-mqttTlsInsecure', c.mqttTlsInsecure);
      setVal('cfg-mqttTlsFingerprint', c.mqttTlsFingerprint);
      setVal('cfg-mqttCaCert', c.mqttCaCert);
      setVal('cfg-logLevel', String(c.logLevel ?? 2));
      setChk('cfg-syslogEnabled', c.syslogEnabled);
      setVal('cfg-syslogHost', c.syslogHost);
      setVal('cfg-syslogPort', c.syslogPort);
      setVal('cfg-otaMode', String(c.otaMode ?? 1));
      setVal('cfg-otaTargetLang', c.otaTargetLang || LANG);
      applyCapabilities();
      updatePinHint();
      refreshHaYaml(true);
    } catch (err) {
      showBanner(err.message, true);
    }
  }

  $('btn-wifi-scan').addEventListener('click', async () => {
    const list = $('wifi-scan-list');
    list.hidden = false;
    list.textContent = t('common.loading');
    try {
      const data = await api('/api/wifi/scan');
      list.innerHTML = '';
      (data.networks || []).forEach((n) => {
        const b = document.createElement('button');
        b.type = 'button';
        b.className = 'btn small';
        b.textContent = `${n.ssid} (${n.rssi} dBm)`;
        b.addEventListener('click', () => { $('cfg-wifiSsid').value = n.ssid; });
        list.appendChild(b);
      });
    } catch (err) {
      list.textContent = err.message;
    }
  });

  $('settings-form').addEventListener('submit', async (e) => {
    e.preventDefault();
    if (!e.target.checkValidity()) {
      const first = e.target.querySelector(':invalid');
      if (first) first.focus();
      return;
    }
    const payload = {
      deviceName: $('cfg-deviceName').value.trim(),
      wifiSsid: $('cfg-wifiSsid').value,
      wifiPass: $('cfg-wifiPass').value,
      wifiStaticIp: $('cfg-wifiStaticIp').checked,
      ip: $('cfg-ip').value.trim(),
      gateway: $('cfg-gateway').value.trim(),
      subnet: $('cfg-subnet').value.trim(),
      dns: $('cfg-dns').value.trim(),
      apSsid: $('cfg-apSsid').value.trim(),
      apPass: $('cfg-apPass').value,
      meterProfileId: $('cfg-meterProfileId').value,
      hideExportInUi: $('cfg-hideExportInUi').checked,
      customProtocol: Number($('cfg-customProtocol').value),
      customBaud: Number($('cfg-customBaud').value),
      obisImport: $('cfg-obisImport').value.trim(),
      obisExport: $('cfg-obisExport').value.trim(),
      obisPower: $('cfg-obisPower').value.trim(),
      irTxInvert: $('cfg-irTxInvert').checked,
      mqttEnabled: $('cfg-mqttEnabled').checked,
      mqttHost: $('cfg-mqttHost').value.trim(),
      mqttPort: Number($('cfg-mqttPort').value),
      mqttUser: $('cfg-mqttUser').value,
      mqttPass: $('cfg-mqttPass').value,
      mqttBaseTopic: $('cfg-mqttBaseTopic').value.trim(),
      mqttIntervalSec: Number($('cfg-mqttIntervalSec').value),
      mqttRetain: $('cfg-mqttRetain').checked,
      haDiscoveryEnabled: $('cfg-haDiscoveryEnabled').checked,
      haDiscoveryPrefix: $('cfg-haDiscoveryPrefix').value.trim(),
      mqttTlsEnabled: caps.tls ? $('cfg-mqttTlsEnabled').checked : false,
      mqttTlsInsecure: $('cfg-mqttTlsInsecure').checked,
      mqttTlsFingerprint: $('cfg-mqttTlsFingerprint').value.trim(),
      mqttCaCert: $('cfg-mqttCaCert').value.trim(),
      logLevel: Number($('cfg-logLevel').value),
      syslogEnabled: $('cfg-syslogEnabled').checked,
      syslogHost: $('cfg-syslogHost').value.trim(),
      syslogPort: Number($('cfg-syslogPort').value),
      otaMode: Number($('cfg-otaMode').value),
      otaTargetLang: $('cfg-otaTargetLang').value,
      webPinEnabled: $('cfg-webPinEnabled').checked,
      webPin: $('cfg-webPin').value
    };
    try {
      const res = await api('/api/config', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(payload)
      });
      if (res.token) {
        setAuthToken(res.token);
        $('btn-lock').hidden = false;
      } else if (!payload.webPinEnabled) {
        setAuthToken('');
        $('btn-lock').hidden = true;
      }
      showBanner(t('common.saved'));
      $('cfg-wifiPass').value = '';
      $('cfg-mqttPass').value = '';
      $('cfg-apPass').value = '';
      $('cfg-webPin').value = '';
      refreshHaYaml();
    } catch (err) {
      showBanner(err.message, true);
    }
  });

  // PIN Assistant
  $('pin-form').addEventListener('submit', async (e) => {
    e.preventDefault();
    if (!e.target.checkValidity()) {
      const first = e.target.querySelector(':invalid');
      if (first) first.focus();
      return;
    }
    const pin = $('pin-input').value;
    try {
      await api('/api/pin/send', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({
          pin,
          enableInf: $('pin-inf').checked,
          disablePin: $('pin-disable').checked,
          infSteps: Number($('pin-steps').value) || 0
        })
      });
      $('pin-input').value = '';
      showBanner(t('settings.pin.sent'));
    } catch (err) {
      showBanner(err.message, true);
    }
  });

  // OTA check/install/manual upload
  $('btn-ota-check').addEventListener('click', async () => {
    $('ota-status').textContent = t('common.loading');
    otaBusy = true;
    try {
      const res = await api('/api/system/ota', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ action: 'check', targetLang: $('cfg-otaTargetLang').value })
      });
      if (res.updateAvailable) {
        $('ota-status').textContent = t('settings.ota.update_available', { version: res.latestVersion });
        $('btn-ota-install').hidden = false;
      } else {
        $('ota-status').textContent = t('settings.ota.up_to_date');
        $('btn-ota-install').hidden = true;
      }
    } catch (err) {
      $('ota-status').textContent = err.message;
    } finally {
      otaBusy = false;
    }
  });

  $('btn-ota-install').addEventListener('click', async () => {
    otaBusy = true;
    try {
      await api('/api/system/ota', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ action: 'install', targetLang: $('cfg-otaTargetLang').value })
      });
      showBanner(t('settings.ota.installing'));
    } catch (err) {
      showBanner(err.message, true);
    } finally {
      otaBusy = false;
    }
  });

  $('ota-upload-form').addEventListener('submit', async (e) => {
    e.preventDefault();
    const file = $('ota-file').files[0];
    if (!file) return;
    if (caps.maxUploadBytes > 0 && file.size > caps.maxUploadBytes) {
      showBanner(t('ota.error.too_large_use_updater', {
        size: nf0.format(Math.ceil(file.size / 1024)),
        max: nf0.format(Math.floor(caps.maxUploadBytes / 1024))
      }), true);
      return;
    }
    const fd = new FormData();
    fd.append('firmware', file);
    const btn = $('btn-ota-upload');
    btn.disabled = true;
    otaBusy = true;
    try {
      await api('/api/system/ota', { method: 'POST', body: fd });
      showBanner(t('settings.ota.installing'));
    } catch (err) {
      showBanner(err.message, true);
    } finally {
      otaBusy = false;
      btn.disabled = false;
    }
  });

  // Reboot & 2-step Factory Reset via native <dialog>
  $('btn-reboot').addEventListener('click', async () => {
    await api('/api/system/reset', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ action: 'reboot' })
    }).catch(() => {});
    showBanner(t('common.ok'));
  });

  const dlg = $('factory-dialog');
  $('btn-factory-open').addEventListener('click', () => dlg.showModal());
  dlg.addEventListener('close', async () => {
    const val = dlg.returnValue;
    dlg.returnValue = '';
    if (val === 'confirm') {
      try {
        await api('/api/system/reset', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ action: 'factory_reset', confirm: true })
        });
        showBanner(t('common.ok'));
      } catch (err) {
        showBanner(err.message, true);
      }
    }
  });

  // Accessible :user-invalid ARIA sync
  const flagged = new WeakSet();
  const linkError = (el, shown) => {
    const eid = el.dataset.error;
    if (!eid) return;
    const ids = (el.getAttribute('aria-describedby') || '').split(/\s+/).filter((x) => x && x !== eid);
    if (shown) ids.push(eid);
    if (ids.length) el.setAttribute('aria-describedby', ids.join(' '));
    else el.removeAttribute('aria-describedby');
  };
  const syncAria = (el, announce = false) => {
    if (!el.matches?.('input, select, textarea')) return;
    const invalid = el.matches(':user-invalid');
    if (invalid) {
      el.setAttribute('aria-invalid', 'true');
      linkError(el, true);
      flagged.add(el);
      if (announce && el.dataset.error) {
        const msg = $(el.dataset.error);
        if (msg) $('sr-announcer').textContent = msg.textContent;
      }
    } else if (flagged.has(el) || el.getAttribute('aria-invalid') !== 'true') {
      el.setAttribute('aria-invalid', 'false');
      linkError(el, false);
      flagged.delete(el);
    }
  };
  document.querySelectorAll('input, select, textarea').forEach((el) => syncAria(el));
  document.addEventListener('blur', (e) => syncAria(e.target, true), true);
  document.addEventListener('input', (e) => { if (e.target.hasAttribute('aria-invalid')) syncAria(e.target); });
  document.addEventListener('invalid', (e) => syncAria(e.target), true);

  async function initAuth() {
    try {
      const res = await fetch('/api/auth/status', {
        headers: getAuthToken() ? { 'X-LumiWatt-Token': getAuthToken() } : {}
      });
      const data = await res.json().catch(() => ({}));
      if (data.deviceName) {
        $('device-title').textContent = data.deviceName;
        document.title = data.deviceName;
      }
      $('btn-lock').hidden = !data.pinEnabled;
      if (data.pinEnabled && !data.authenticated) {
        setLocked(true);
      } else {
        setLocked(false);
        scheduleStatusPoll(0);
      }
    } catch (_) {
      setLocked(false);
      scheduleStatusPoll(0);
    }
  }

  applyI18n();
  $('ui-refresh-sec').value = String(uiRefreshSec);
  initAuth();
})();
