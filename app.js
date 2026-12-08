/* ==========================================================================
   AirGuard 4-Quadrant Chibi Dashboard — ESP32 Web Serial + Alert Engine
   ========================================================================== */

(() => {
  'use strict';

  const STORAGE_KEY = 'airguard_thresholds_v2';
  const MQTT_STORAGE_KEY = 'airguard_mqtt_v2';
  const MAX_HISTORY = 28;
  const MAX_CSV_ROWS = 500;

  const DEFAULT_MQTT = {
    preset: 'wss://broker.emqx.io:8084/mqtt',
    customUrl: '',
    deviceId: 'stm32-esp32-01',
    username: '',
    password: '',
    autoConnect: true,
  };

  const DEFAULT_THRESHOLDS = {
    temp: { min: 0, max: 50, lowDanger: 14, lowWarn: 18, warn: 38, danger: 43 },
    hum:  { min: 0, max: 100, lowDanger: 30, lowWarn: 40, warn: 70, danger: 85 },
    co2:  { min: 350, max: 2500, warn: 800, danger: 1200 },
    gas:  { min: 0, max: 1500, warn: 300, danger: 700 },
  };

  let thresholds = loadThresholds();
  let mqttConfig = loadMqttConfig();

  // Live sensor state
  const state = {
    temp: null,
    hum: null,
    co2: null,
    gas: null,
    relay: 0,
    history: { temp: [], hum: [], co2: [], gas: [] },
    stats: {
      temp: { min: Infinity, max: -Infinity },
      hum:  { min: Infinity, max: -Infinity },
      co2:  { min: Infinity, max: -Infinity },
      gas:  { min: Infinity, max: -Infinity },
    },
    levels: { temp: 'idle', hum: 'idle', co2: 'idle', gas: 'idle' },
    csvRows: [],
  };

  // Serial state
  let serialPort = null;
  let serialReader = null;
  let serialWriter = null;
  let readableClosed = null;
  let writableClosed = null;
  let isConnected = false;

  // MQTT (Internet WiFi/4G) state
  let mqttClient = null;
  let isMqttConnected = false;
  let lastPacketTimeMs = 0;
  let lastPacketSource = '';
  let freshnessTimer = null;

  // Demo & Sound state
  let demoActive = false;
  let demoAuto = true;
  let demoTimer = null;
  let demoTick = 0;
  let soundMuted = false;
  let audioCtx = null;
  let lastBeepTime = 0;

  // DOM helpers
  const $ = (id) => document.getElementById(id);

  const ui = {
    connectionPill: $('connectionPill'),
    connectionLabel: $('connectionLabel'),
    lastUpdateText: $('lastUpdateText'),
    baudRateSelect: $('baudRateSelect'),
    btnMqtt: $('btnMqtt'),
    btnMqttText: $('btnMqttText'),
    btnConnect: $('btnConnect'),
    btnConnectText: $('btnConnectText'),
    btnRelay: $('btnRelay'),
    btnRelayText: $('btnRelayText'),
    btnDemo: $('btnDemo'),
    btnDemoText: $('btnDemoText'),
    btnSound: $('btnSound'),
    btnDrawer: $('btnDrawer'),
    btnDrawerClose: $('btnDrawerClose'),
    drawer: $('drawer'),
    drawerBackdrop: $('drawerBackdrop'),
    serialLog: $('serialLog'),
    serialSendForm: $('serialSendForm'),
    serialInput: $('serialInput'),
    btnMqttTest: $('btnMqttTest'),
    btnClearLog: $('btnClearLog'),
    btnResetStats: $('btnResetStats'),
    btnExportCsv: $('btnExportCsv'),
    btnSaveThresholds: $('btnSaveThresholds'),
    btnDefaultThresholds: $('btnDefaultThresholds'),
    protocolTopicPreview: $('protocolTopicPreview'),
    // MQTT Modal
    mqttModal: $('mqttModal'),
    mqttModalBackdrop: $('mqttModalBackdrop'),
    btnMqttModalClose: $('btnMqttModalClose'),
    mqttForm: $('mqttForm'),
    mqttBrokerPreset: $('mqttBrokerPreset'),
    mqttCustomUrlWrap: $('mqttCustomUrlWrap'),
    mqttCustomUrl: $('mqttCustomUrl'),
    mqttDeviceId: $('mqttDeviceId'),
    btnGenDeviceId: $('btnGenDeviceId'),
    previewTopicData: $('previewTopicData'),
    previewTopicCmd: $('previewTopicCmd'),
    mqttUser: $('mqttUser'),
    mqttPass: $('mqttPass'),
    mqttAutoConnect: $('mqttAutoConnect'),
    btnCopyEspConfig: $('btnCopyEspConfig'),
    btnMqttDisconnect: $('btnMqttDisconnect'),
    btnMqttConnectSubmit: $('btnMqttConnectSubmit'),
    // Desktop Electron COM Picker Modal
    comModal: $('comModal'),
    comModalBackdrop: $('comModalBackdrop'),
    btnComModalClose: $('btnComModalClose'),
    btnComModalCancel: $('btnComModalCancel'),
    comPortList: $('comPortList'),
    // Demo
    demoBar: $('demoBar'),
    btnDemoClose: $('btnDemoClose'),
    btnDemoAuto: $('btnDemoAuto'),
    simTemp: $('simTemp'),
    simHum: $('simHum'),
    simCo2: $('simCo2'),
    simGas: $('simGas'),
    simLblTemp: $('simLblTemp'),
    simLblHum: $('simLblHum'),
    simLblCo2: $('simLblCo2'),
    simLblGas: $('simLblGas'),
    toast: $('toast'),
  };

  function loadMqttConfig() {
    try {
      const saved = JSON.parse(localStorage.getItem(MQTT_STORAGE_KEY));
      const merged = { ...DEFAULT_MQTT, ...(saved || {}) };
      const params = new URLSearchParams(window.location.search);
      if (params.get('device')) merged.deviceId = params.get('device').replace(/[^A-Za-z0-9_-]/g, '');
      if (params.get('autoconnect') === '1') merged.autoConnect = true;
      return merged;
    } catch {
      return { ...DEFAULT_MQTT };
    }
  }

  function saveMqttConfig() {
    localStorage.setItem(MQTT_STORAGE_KEY, JSON.stringify(mqttConfig));
  }

  function getMqttBrokerUrl() {
    return mqttConfig.preset === 'custom' ? mqttConfig.customUrl.trim() : mqttConfig.preset;
  }

  function getMqttTopics(deviceId = mqttConfig.deviceId) {
    const cleanId = (deviceId || 'stm32-esp32-01').trim().replace(/[^A-Za-z0-9_-]/g, '') || 'stm32-esp32-01';
    return {
      data: `airguard/${cleanId}/data`,
      cmd:  `airguard/${cleanId}/cmd`,
      id:   cleanId,
    };
  }

  function refreshConnectionBadge() {
    if (isMqttConnected) {
      const t = getMqttTopics();
      ui.connectionPill.setAttribute('data-state', 'connected');
      ui.connectionLabel.textContent = `Internet MQTT · ${t.id}`;
      ui.btnRelay.disabled = false;
    } else if (isConnected) {
      const baudRate = Number(ui.baudRateSelect.value) || 115200;
      ui.connectionPill.setAttribute('data-state', 'connected');
      ui.connectionLabel.textContent = `ESP32 COM · ${baudRate} bps`;
      ui.btnRelay.disabled = false;
    } else if (demoActive) {
      ui.connectionPill.setAttribute('data-state', 'demo');
      ui.connectionLabel.textContent = 'Chế độ Mô phỏng';
      ui.btnRelay.disabled = false;
    } else {
      ui.connectionPill.setAttribute('data-state', 'disconnected');
      ui.connectionLabel.textContent = 'Chưa kết nối';
      ui.btnRelay.disabled = true;
    }
  }

  /* ------------------------------------------------------------------------
     Thresholds & Meter Zone Gradients
     ------------------------------------------------------------------------ */
  function loadThresholds() {
    try {
      const saved = JSON.parse(localStorage.getItem(STORAGE_KEY));
      if (!saved) return structuredClone(DEFAULT_THRESHOLDS);
      return {
        temp: { ...DEFAULT_THRESHOLDS.temp, ...(saved.temp || {}) },
        hum:  { ...DEFAULT_THRESHOLDS.hum,  ...(saved.hum  || {}) },
        co2:  { ...DEFAULT_THRESHOLDS.co2,  ...(saved.co2  || {}) },
        gas:  { ...DEFAULT_THRESHOLDS.gas,  ...(saved.gas  || {}) },
      };
    } catch {
      return structuredClone(DEFAULT_THRESHOLDS);
    }
  }

  function saveThresholdsToStorage() {
    localStorage.setItem(STORAGE_KEY, JSON.stringify(thresholds));
  }

  function pct(val, min, max) {
    return Math.max(0, Math.min(100, ((val - min) / (max - min)) * 100));
  }

  function renderMeterZones() {
    // Temp (bi-directional: lowDanger -> lowWarn -> safe -> warn -> danger)
    const t = thresholds.temp;
    const tLD = pct(t.lowDanger, t.min, t.max);
    const tLW = pct(t.lowWarn, t.min, t.max);
    const tW  = pct(t.warn, t.min, t.max);
    const tD  = pct(t.danger, t.min, t.max);
    $('zones-temp').style.background = `linear-gradient(90deg,
      #3b82f6 0%, #3b82f6 ${tLD}%,
      #38bdf8 ${tLD}%, #38bdf8 ${tLW}%,
      #10b981 ${tLW}%, #10b981 ${tW}%,
      #f59e0b ${tW}%, #f59e0b ${tD}%,
      #ef4444 ${tD}%, #ef4444 100%)`;
    $('scale-temp').innerHTML = `<span>${t.min}°C</span><span>An toàn ${t.lowWarn}–${Math.max(t.lowWarn, t.warn - 1)}°C</span><span>${t.danger}°C</span><span>${t.max}°C</span>`;

    // Humidity (bi-directional)
    const h = thresholds.hum;
    const hLD = pct(h.lowDanger, h.min, h.max);
    const hLW = pct(h.lowWarn, h.min, h.max);
    const hW  = pct(h.warn, h.min, h.max);
    const hD  = pct(h.danger, h.min, h.max);
    $('zones-hum').style.background = `linear-gradient(90deg,
      #ef4444 0%, #ef4444 ${hLD}%,
      #f59e0b ${hLD}%, #f59e0b ${hLW}%,
      #10b981 ${hLW}%, #10b981 ${hW}%,
      #f59e0b ${hW}%, #f59e0b ${hD}%,
      #ef4444 ${hD}%, #ef4444 100%)`;
    $('scale-hum').innerHTML = `<span>${h.min}%</span><span>Lý tưởng ${h.lowWarn}–${h.warn}%</span><span>${h.danger}%</span><span>${h.max}%</span>`;

    // CO2
    const c = thresholds.co2;
    const cW = pct(c.warn, c.min, c.max);
    const cD = pct(c.danger, c.min, c.max);
    $('zones-co2').style.background = `linear-gradient(90deg,
      #10b981 0%, #10b981 ${cW}%,
      #f59e0b ${cW}%, #f59e0b ${cD}%,
      #ef4444 ${cD}%, #ef4444 100%)`;
    $('scale-co2').innerHTML = `<span>${c.min}</span><span>Tốt &lt;${c.warn}</span><span>${c.danger}</span><span>${c.max} ppm</span>`;

    // Gas
    const g = thresholds.gas;
    const gW = pct(g.warn, g.min, g.max);
    const gD = pct(g.danger, g.min, g.max);
    $('zones-gas').style.background = `linear-gradient(90deg,
      #10b981 0%, #10b981 ${gW}%,
      #f59e0b ${gW}%, #f59e0b ${gD}%,
      #ef4444 ${gD}%, #ef4444 100%)`;
    $('scale-gas').innerHTML = `<span>${g.min}</span><span>An toàn &lt;${g.warn}</span><span>${g.danger}</span><span>${g.max} ppm</span>`;
  }

  function populateThresholdInputs() {
    $('th-temp-warn').value = thresholds.temp.warn;
    $('th-temp-danger').value = thresholds.temp.danger;
    $('th-temp-low-warn').value = thresholds.temp.lowWarn;
    $('th-temp-low-danger').value = thresholds.temp.lowDanger;

    $('th-hum-warn').value = thresholds.hum.warn;
    $('th-hum-danger').value = thresholds.hum.danger;
    $('th-hum-low-warn').value = thresholds.hum.lowWarn;
    $('th-hum-low-danger').value = thresholds.hum.lowDanger;

    $('th-co2-warn').value = thresholds.co2.warn;
    $('th-co2-danger').value = thresholds.co2.danger;

    $('th-gas-warn').value = thresholds.gas.warn;
    $('th-gas-danger').value = thresholds.gas.danger;
  }

  /* ------------------------------------------------------------------------
     Alert Evaluator + Chibi Reactions
     ------------------------------------------------------------------------ */
  function evaluateMetric(key, val) {
    const t = thresholds[key];
    if (val === null || Number.isNaN(val)) {
      return {
        level: 'idle',
        badge: 'Đang chờ',
        advice: 'Chưa có dữ liệu đo.',
        speech: 'Đang chờ tín hiệu từ ESP32...',
      };
    }

    if (key === 'temp') {
      if (val >= t.danger) {
        return {
          level: 'danger',
          badge: 'Nguy hiểm · Quá nóng',
          advice: 'Nhiệt độ quá cao! Cần bật quạt/làm mát và kiểm tra nguồn nhiệt ngay.',
          speech: 'Nóng quá trời ơi!! Bật quạt cứu mình với!!',
        };
      }
      if (val >= t.warn) {
        return {
          level: 'warn',
          badge: 'Cảnh báo · Hơi nóng',
          advice: 'Nhiệt độ bắt đầu cao hơn mức dễ chịu, nên tăng cường thông gió.',
          speech: 'Hơi nóng rồi đó nha, mở quạt chút đi!',
        };
      }
      if (val <= t.lowDanger) {
        return {
          level: 'danger',
          badge: 'Nguy hiểm · Rất lạnh',
          advice: 'Nhiệt độ xuống rất thấp! Chú ý giữ ấm và kiểm tra môi trường.',
          speech: 'Lạnh run cầm cập luôn rồi!!',
        };
      }
      if (val < t.lowWarn) {
        return {
          level: 'warn',
          badge: 'Cảnh báo · Hơi lạnh',
          advice: 'Không gian hơi lạnh so với mức lý tưởng.',
          speech: 'Trời se lạnh rồi, nhớ giữ ấm nhé!',
        };
      }
      return {
        level: 'safe',
        badge: 'An toàn · Dễ chịu',
        advice: 'Nhiệt độ ổn định, thoải mái cho sinh hoạt và thiết bị.',
        speech: 'Nhiệt độ mát mẻ dễ chịu quá đi!',
      };
    }

    if (key === 'hum') {
      if (val >= t.danger) {
        return {
          level: 'danger',
          badge: 'Nguy hiểm · Quá ẩm',
          advice: 'Độ ẩm rất cao! Nguy cơ ẩm mốc và đọng sương lên linh kiện điện tử.',
          speech: 'Ẩm ướt quá đi! Mình phải bung ô rồi nè!!',
        };
      }
      if (val >= t.warn) {
        return {
          level: 'warn',
          badge: 'Cảnh báo · Độ ẩm cao',
          advice: 'Không khí khá ẩm, nên mở thoáng hoặc bật chế độ hút ẩm.',
          speech: 'Hơi nồm ẩm đó, chú ý thông thoáng nha!',
        };
      }
      if (val <= t.lowDanger) {
        return {
          level: 'danger',
          badge: 'Nguy hiểm · Quá khô',
          advice: 'Không khí quá hanh khô! Dễ gây khô da và tĩnh điện.',
          speech: 'Khô quá mất thôi! Cần thêm hơi ẩm ngay!!',
        };
      }
      if (val <= t.lowWarn) {
        return {
          level: 'warn',
          badge: 'Cảnh báo · Hơi khô',
          advice: 'Độ ẩm thấp hơn mức lý tưởng, nên bù ẩm nhẹ.',
          speech: 'Hơi khô một chút rồi nè!',
        };
      }
      return {
        level: 'safe',
        badge: 'An toàn · Cân bằng',
        advice: 'Độ ẩm ở ngưỡng lý tưởng, dễ chịu và an toàn cho mạch.',
        speech: 'Độ ẩm trong lành, tuyệt vời luôn!',
      };
    }

    if (key === 'co2') {
      if (val >= t.danger) {
        return {
          level: 'danger',
          badge: 'Nguy hiểm · CO₂ cao',
          advice: 'Không khí bí và nồng độ CO₂ rất cao! Mở cửa & bật quạt hút ngay.',
          speech: 'Khó thở quá!! Mở cửa thông gió ngay đi!!',
        };
      }
      if (val >= t.warn) {
        return {
          level: 'warn',
          badge: 'Cảnh báo · Hơi bí',
          advice: 'CO₂ tăng lên mức trung bình, nên hé cửa hoặc bật quạt thông gió.',
          speech: 'Hơi ngột ngạt rồi, mình đeo khẩu trang đây...',
        };
      }
      return {
        level: 'safe',
        badge: 'An toàn · Trong lành',
        advice: 'Chất lượng không khí tốt, nồng độ CO₂ trong ngưỡng an toàn.',
        speech: 'Không khí trong lành, hít thở thật đã!',
      };
    }

    // Gas
    if (val >= t.danger) {
      return {
        level: 'danger',
        badge: 'Nguy hiểm · Rò gas',
        advice: 'PHÁT HIỆN KHÍ GAS CAO! Khóa van gas, mở cửa, không bật công tắc lửa!',
        speech: 'DỪNG LẠI!! PHÁT HIỆN RÒ RỈ KHÍ GAS!!',
      };
    }
    if (val >= t.warn) {
      return {
        level: 'warn',
        badge: 'Cảnh báo · Có khí gas',
        advice: 'Cảm biến ghi nhận khí dễ cháy tăng cao. Hãy kiểm tra khu vực bếp/bình gas.',
        speech: 'Ủa có mùi gas nhẹ! Kiểm tra ngay nhé!',
      };
    }
    return {
      level: 'safe',
      badge: 'An toàn · Không rò rỉ',
      advice: 'Không phát hiện rò rỉ khí gas dễ cháy trong không gian.',
      speech: 'An toàn 100%! Không có rò rỉ khí gas!',
    };
  }

  /* ------------------------------------------------------------------------
     UI Rendering & Sparklines
     ------------------------------------------------------------------------ */
  function formatMetric(key, val) {
    if (val === null || Number.isNaN(val)) return '--';
    if (key === 'temp' || key === 'hum') return Number(val).toFixed(1);
    return Math.round(Number(val)).toString();
  }

  function updateSparkline(key) {
    const svg = $(`spark-${key}`);
    const pts = state.history[key];
    const lineEl = svg.querySelector('.spark-line');
    const areaEl = svg.querySelector('.spark-area');
    if (!pts || pts.length < 2) {
      lineEl.setAttribute('d', '');
      areaEl.setAttribute('d', '');
      return;
    }

    const W = 240;
    const H = 44;
    const padY = 5;
    let minV = Math.min(...pts);
    let maxV = Math.max(...pts);
    if (maxV - minV < 1) {
      minV -= 1;
      maxV += 1;
    }

    const coords = pts.map((v, idx) => {
      const x = (idx / (pts.length - 1)) * W;
      const y = H - padY - ((v - minV) / (maxV - minV)) * (H - padY * 2);
      return [x, y];
    });

    const lineD = coords.map(([x, y], i) => `${i === 0 ? 'M' : 'L'}${x.toFixed(1)},${y.toFixed(1)}`).join(' ');
    const areaD = `${lineD} L${W},${H} L0,${H} Z`;
    lineEl.setAttribute('d', lineD);
    areaEl.setAttribute('d', areaD);
  }

  function renderMetric(key, val) {
    const card = $(`card-${key}`);
    const evalRes = evaluateMetric(key, val);
    const prevLevel = state.levels[key];
    state.levels[key] = evalRes.level;

    card.setAttribute('data-level', evalRes.level);
    $(`val-${key}`).textContent = formatMetric(key, val);
    $(`badge-${key}`).querySelector('.badge-text').textContent = evalRes.badge;
    $(`advice-${key}`).textContent = evalRes.advice;
    $(`speech-${key}`).textContent = evalRes.speech;

    // Position meter thumb
    const t = thresholds[key];
    const thumbPct = val === null ? 0 : pct(val, t.min, t.max);
    $(`thumb-${key}`).style.left = `${thumbPct.toFixed(1)}%`;

    // Min / Max & sparkline
    if (val !== null && !Number.isNaN(val)) {
      const st = state.stats[key];
      if (val < st.min) st.min = val;
      if (val > st.max) st.max = val;
      $(`min-${key}`).textContent = formatMetric(key, st.min);
      $(`max-${key}`).textContent = formatMetric(key, st.max);

      const arr = state.history[key];
      arr.push(val);
      if (arr.length > MAX_HISTORY) arr.shift();
      updateSparkline(key);
    }

    // Trigger danger audio chime on transition or ongoing danger (throttled)
    if (evalRes.level === 'danger' && (prevLevel !== 'danger' || Date.now() - lastBeepTime > 6000)) {
      playDangerBeep(key === 'gas');
    }
  }

  function applyReading(data, sourceLabel = 'ESP32') {
    let updated = false;
    const now = new Date();

    if (data.temp !== undefined && !Number.isNaN(Number(data.temp))) {
      state.temp = Number(data.temp);
      renderMetric('temp', state.temp);
      updated = true;
    }
    if (data.hum !== undefined && !Number.isNaN(Number(data.hum))) {
      state.hum = Number(data.hum);
      renderMetric('hum', state.hum);
      updated = true;
    }
    if (data.co2 !== undefined && !Number.isNaN(Number(data.co2))) {
      state.co2 = Number(data.co2);
      renderMetric('co2', state.co2);
      updated = true;
    }
    if (data.gas !== undefined && !Number.isNaN(Number(data.gas))) {
      state.gas = Number(data.gas);
      renderMetric('gas', state.gas);
      updated = true;
    }
    if (data.relay !== undefined) {
      updateRelayButton(Number(data.relay) ? 1 : 0);
    }

    if (updated) {
      lastPacketTimeMs = Date.now();
      lastPacketSource = sourceLabel;
      ui.lastUpdateText.textContent = `Trực tiếp từ ${sourceLabel} · lúc ${now.toLocaleTimeString('vi-VN')}`;
      state.csvRows.push({
        time: now.toLocaleTimeString('vi-VN'),
        temp: state.temp ?? '',
        hum: state.hum ?? '',
        co2: state.co2 ?? '',
        gas: state.gas ?? '',
        relay: state.relay,
      });
      if (state.csvRows.length > MAX_CSV_ROWS) state.csvRows.shift();
    }
  }

  function updateRelayButton(relayVal) {
    state.relay = relayVal ? 1 : 0;
    ui.btnRelayText.textContent = state.relay ? 'Điều khiển: BẬT' : 'Điều khiển: TẮT';
    ui.btnRelay.classList.toggle('relay-on', state.relay === 1);
  }

  /* ------------------------------------------------------------------------
     Flexible ESP32 Serial Parser (JSON + Key:Value text fallback)
     ------------------------------------------------------------------------ */
  function parseSerialLine(line) {
    const trimmed = line.trim();
    if (!trimmed) return null;

    // 1) Try JSON (even if prefixed with log noise before '{')
    const jsonStart = trimmed.indexOf('{');
    const jsonEnd = trimmed.lastIndexOf('}');
    if (jsonStart !== -1 && jsonEnd > jsonStart) {
      try {
        const raw = JSON.parse(trimmed.slice(jsonStart, jsonEnd + 1));
        const normalized = {};
        const pick = (obj, keys) => {
          for (const k of keys) {
            if (obj[k] !== undefined && obj[k] !== null && obj[k] !== '') return Number(obj[k]);
          }
          return undefined;
        };

        const temp  = pick(raw, ['temp', 'temperature', 'nhietdo', 't', 'T']);
        const hum   = pick(raw, ['hum', 'humidity', 'doam', 'h', 'H']);
        const co2   = pick(raw, ['co2', 'co2_ppm', 'CO2', 'ppm_co2']);
        const gas   = pick(raw, ['gas', 'lpg', 'gas_ppm', 'GAS', 'mq2', 'smoke', 'khigas']);
        const relay = pick(raw, ['relay', 'led', 'fan', 'state', 'RELAY']);

        if (temp !== undefined) normalized.temp = temp;
        if (hum !== undefined) normalized.hum = hum;
        if (co2 !== undefined) normalized.co2 = co2;
        if (gas !== undefined) normalized.gas = gas;
        if (relay !== undefined) normalized.relay = relay;

        if (Object.keys(normalized).length > 0) return normalized;
      } catch {
        // Fall through to text parser
      }
    }

    // 2) Fallback plain-text parser: e.g. "TEMP:28.5,HUM:65,CO2:450,GAS:120"
    const normalized = {};
    const regex = /\b(temp|temperature|nhietdo|hum|humidity|doam|co2|gas|lpg|mq2|smoke|relay|led)\s*[:=]\s*(-?\d+(?:\.\d+)?)/gi;
    let m;
    while ((m = regex.exec(trimmed)) !== null) {
      const k = m[1].toLowerCase();
      const v = Number(m[2]);
      if (k === 'temp' || k === 'temperature' || k === 'nhietdo') normalized.temp = v;
      else if (k === 'hum' || k === 'humidity' || k === 'doam') normalized.hum = v;
      else if (k === 'co2') normalized.co2 = v;
      else if (k === 'gas' || k === 'lpg' || k === 'mq2' || k === 'smoke') normalized.gas = v;
      else if (k === 'relay' || k === 'led') normalized.relay = v;
    }

    return Object.keys(normalized).length > 0 ? normalized : null;
  }

  /* ------------------------------------------------------------------------
     Web Serial API (ESP32 COM Connection)
     ------------------------------------------------------------------------ */
  async function connectSerial() {
    if (!('serial' in navigator)) {
      showToast('Trình duyệt không hỗ trợ Web Serial! Hãy mở bằng Chrome hoặc Edge qua MoWebGiamSat.bat.');
      appendLog('Lỗi: navigator.serial không khả dụng (hãy dùng Chrome/Edge tại http://localhost:8080).', 'err');
      return;
    }

    try {
      const baudRate = Number(ui.baudRateSelect.value) || 115200;
      serialPort = await navigator.serial.requestPort();
      await serialPort.open({ baudRate });

      // Stop demo or MQTT if running so live COM data takes over cleanly
      if (demoActive) stopDemo();
      if (mqttClient) disconnectMqtt(true);

      isConnected = true;
      ui.btnConnect.classList.add('connected');
      ui.btnConnectText.textContent = 'Ngắt COM';
      ui.baudRateSelect.disabled = true;
      refreshConnectionBadge();

      appendLog(`Đã kết nối cổng COM ESP32 (${baudRate} bps).`, 'sys');
      showToast(`Đã kết nối ESP32 (${baudRate} bps)`);

      const encoder = new TextEncoderStream();
      writableClosed = encoder.readable.pipeTo(serialPort.writable);
      serialWriter = encoder.writable.getWriter();

      const decoder = new TextDecoderStream();
      readableClosed = serialPort.readable.pipeTo(decoder.writable);
      serialReader = decoder.readable.getReader();

      readSerialLoop();
    } catch (err) {
      if (err && err.name === 'NotFoundError') {
        appendLog('Đã hủy chọn cổng COM.', 'sys');
      } else {
        appendLog(`Không thể mở cổng COM: ${err.message}`, 'err');
        showToast('Lỗi mở cổng COM (kiểm tra Arduino Serial Monitor đã đóng chưa).');
      }
      await disconnectSerial(true);
    }
  }

  async function readSerialLoop() {
    let buffer = '';
    try {
      while (true) {
        const { value, done } = await serialReader.read();
        if (done) break;
        buffer += value;
        const lines = buffer.split(/\r?\n/);
        buffer = lines.pop() ?? '';

        for (const line of lines) {
          const clean = line.trim();
          if (!clean) continue;
          appendLog(clean, 'rx');
          const parsed = parseSerialLine(clean);
          if (parsed) applyReading(parsed, 'ESP32 COM');
        }
      }
    } catch (err) {
      if (isConnected) {
        appendLog(`Mất kết nối cổng COM: ${err.message}`, 'err');
        showToast('Mất kết nối ESP32!');
      }
    } finally {
      if (isConnected) await disconnectSerial(true);
    }
  }

  async function disconnectSerial(silent = false) {
    isConnected = false;
    try {
      if (serialReader) {
        await serialReader.cancel().catch(() => {});
        await readableClosed?.catch(() => {});
        serialReader = null;
      }
      if (serialWriter) {
        await serialWriter.close().catch(() => {});
        await writableClosed?.catch(() => {});
        serialWriter = null;
      }
      if (serialPort) {
        await serialPort.close().catch(() => {});
        serialPort = null;
      }
    } catch {
      // Ignore cleanup exceptions
    }

    ui.btnConnect.classList.remove('connected');
    ui.btnConnectText.textContent = 'Cổng COM';
    ui.baudRateSelect.disabled = false;
    refreshConnectionBadge();

    if (!silent) {
      appendLog('Đã ngắt kết nối cổng COM.', 'sys');
      showToast('Đã ngắt kết nối cổng COM');
    }
  }

  /* ------------------------------------------------------------------------
     Internet Remote MQTT over WebSocket (WiFi / 4G anywhere)
     ------------------------------------------------------------------------ */
  function setMqttModalOpen(open) {
    ui.mqttModal.hidden = !open;
    ui.mqttModalBackdrop.hidden = !open;
    if (open) syncMqttFormFromConfig();
  }

  function syncMqttFormFromConfig() {
    ui.mqttBrokerPreset.value = mqttConfig.preset;
    ui.mqttCustomUrl.value = mqttConfig.customUrl || '';
    ui.mqttCustomUrlWrap.hidden = mqttConfig.preset !== 'custom';
    ui.mqttDeviceId.value = mqttConfig.deviceId;
    ui.mqttUser.value = mqttConfig.username || '';
    ui.mqttPass.value = mqttConfig.password || '';
    ui.mqttAutoConnect.checked = Boolean(mqttConfig.autoConnect);
    ui.btnMqttDisconnect.hidden = !mqttClient;
    ui.btnMqttConnectSubmit.textContent = isMqttConnected ? 'Kết nối lại' : 'Kết nối Internet';
    updateMqttTopicPreviews();
  }

  function updateMqttTopicPreviews() {
    const t = getMqttTopics(ui.mqttDeviceId.value || mqttConfig.deviceId);
    ui.previewTopicData.textContent = t.data;
    ui.previewTopicCmd.textContent = t.cmd;

    const brokerDisplay = (ui.mqttBrokerPreset.value === 'custom'
      ? (ui.mqttCustomUrl.value.trim() || 'custom-broker')
      : ui.mqttBrokerPreset.value.replace(/^wss:\/\//, '').split(':')[0]);
    if (ui.protocolTopicPreview) {
      ui.protocolTopicPreview.textContent =
        `Broker : ${brokerDisplay} (TCP 1883 / WSS 8084)\n` +
        `Data   : ${t.data}\n` +
        `Command: ${t.cmd}`;
    }
  }

  function connectMqtt() {
    if (typeof window.mqtt === 'undefined') {
      showToast('Chưa tải được thư viện MQTT (vendor/mqtt.min.js).');
      appendLog('Lỗi: Không tìm thấy window.mqtt.', 'err');
      return;
    }

    const url = getMqttBrokerUrl();
    if (!url || (!url.startsWith('wss://') && !url.startsWith('ws://'))) {
      showToast('Địa chỉ Broker phải bắt đầu bằng wss:// hoặc ws://');
      return;
    }

    // Stop demo or COM if active
    if (demoActive) stopDemo();
    if (isConnected) disconnectSerial(true);
    if (mqttClient) disconnectMqtt(true);

    const topics = getMqttTopics();
    const clientId = `airguard_web_${Math.random().toString(16).slice(2, 10)}`;

    const opts = {
      clientId,
      clean: true,
      connectTimeout: 10000,
      reconnectPeriod: 4000,
      keepalive: 45,
    };
    if (mqttConfig.username.trim()) opts.username = mqttConfig.username.trim();
    if (mqttConfig.password) opts.password = mqttConfig.password;

    ui.connectionPill.setAttribute('data-state', 'connecting');
    ui.connectionLabel.textContent = 'Đang kết nối MQTT...';
    ui.btnMqttText.textContent = 'Đang nối...';
    appendLog(`Đang kết nối MQTT Broker: ${url} (Device: ${topics.id})...`, 'sys');

    try {
      mqttClient = window.mqtt.connect(url, opts);
    } catch (err) {
      appendLog(`Lỗi khởi tạo MQTT: ${err.message}`, 'err');
      showToast(`Lỗi MQTT: ${err.message}`);
      refreshConnectionBadge();
      ui.btnMqttText.textContent = 'WiFi / MQTT';
      return;
    }

    mqttClient.on('connect', () => {
      isMqttConnected = true;
      ui.btnMqtt.classList.add('connected');
      ui.btnMqttText.textContent = 'MQTT: Đã nối';
      ui.btnMqttDisconnect.hidden = false;
      refreshConnectionBadge();

      mqttClient.subscribe(topics.data, { qos: 0 }, (err) => {
        if (err) {
          appendLog(`Lỗi đăng ký topic ${topics.data}: ${err.message}`, 'err');
        } else {
          appendLog(`Đã kết nối Internet MQTT! Đang lắng nghe: ${topics.data}`, 'sys');
          showToast(`Đã kết nối MQTT (${topics.id})`);
        }
      });
    });

    mqttClient.on('message', (topic, payload) => {
      const text = payload.toString('utf8').trim();
      if (!text) return;
      appendLog(`MQTT [${topic}] ${text}`, 'rx');
      const parsed = parseSerialLine(text);
      if (parsed) applyReading(parsed, 'ESP32 WiFi/MQTT');
    });

    mqttClient.on('reconnect', () => {
      isMqttConnected = false;
      ui.connectionPill.setAttribute('data-state', 'connecting');
      ui.connectionLabel.textContent = 'Đang kết nối lại MQTT...';
      appendLog('Đang tự động kết nối lại MQTT Broker...', 'sys');
    });

    mqttClient.on('error', (err) => {
      appendLog(`Lỗi MQTT: ${err?.message || err}`, 'err');
    });

    mqttClient.on('close', () => {
      if (isMqttConnected) {
        isMqttConnected = false;
        ui.btnMqtt.classList.remove('connected');
        ui.btnMqttText.textContent = 'WiFi / MQTT';
        refreshConnectionBadge();
      }
    });
  }

  function disconnectMqtt(silent = false) {
    if (mqttClient) {
      try {
        mqttClient.end(true);
      } catch {
        // Ignore cleanup errors
      }
      mqttClient = null;
    }
    isMqttConnected = false;
    ui.btnMqtt.classList.remove('connected');
    ui.btnMqttText.textContent = 'WiFi / MQTT';
    ui.btnMqttDisconnect.hidden = true;
    refreshConnectionBadge();

    if (!silent) {
      appendLog('Đã ngắt kết nối Internet MQTT.', 'sys');
      showToast('Đã ngắt kết nối MQTT');
    }
  }

  function sendMqttTestPacket() {
    if (!isMqttConnected || !mqttClient) {
      showToast('Hãy kết nối WiFi / MQTT trước khi gửi gói test!');
      setMqttModalOpen(true);
      return;
    }
    const topics = getMqttTopics();
    const payload = JSON.stringify({
      temp: Number((25.5 + Math.random() * 14).toFixed(1)),
      hum: Math.round(52 + Math.random() * 38),
      co2: Math.round(450 + Math.random() * 950),
      gas: Math.round(80 + Math.random() * 680),
      relay: state.relay,
    });
    mqttClient.publish(topics.data, payload, { qos: 0 });
    appendLog(`TX Test → [${topics.data}] ${payload}`, 'tx');
    showToast('Đã gửi 1 gói test qua Internet MQTT!');
  }

  async function sendSerialCommand(cmd) {
    const line = cmd.trim();
    if (!line) return;

    // 1. Send over Internet MQTT if connected
    if (isMqttConnected && mqttClient) {
      const topics = getMqttTopics();
      mqttClient.publish(topics.cmd, line, { qos: 0 }, (err) => {
        if (err) {
          appendLog(`Lỗi gửi lệnh MQTT: ${err.message}`, 'err');
        } else {
          appendLog(`TX MQTT → [${topics.cmd}] ${line}`, 'tx');
          if (line.includes('CMD:RELAY:1')) updateRelayButton(1);
          else if (line.includes('CMD:RELAY:0')) updateRelayButton(0);
        }
      });
      return;
    }

    // 2. Demo mode simulation
    if (demoActive && !isConnected) {
      appendLog(`TX (Demo): ${line}`, 'tx');
      if (line.includes('CMD:RELAY:1')) updateRelayButton(1);
      else if (line.includes('CMD:RELAY:0')) updateRelayButton(0);
      return;
    }

    // 3. Send over USB Web Serial COM
    if (!serialWriter) {
      showToast('Chưa kết nối ESP32 (MQTT hoặc COM) để gửi lệnh!');
      return;
    }

    try {
      await serialWriter.write(`${line}\n`);
      appendLog(`TX COM → ${line}`, 'tx');
    } catch (err) {
      appendLog(`Lỗi gửi lệnh: ${err.message}`, 'err');
    }
  }

  /* ------------------------------------------------------------------------
     Demo / Simulation Mode (for instant preview & defense testing)
     ------------------------------------------------------------------------ */
  function startDemo() {
    if (isConnected) {
      showToast('Đang kết nối cổng COM thật — ngắt COM trước khi bật Mô phỏng.');
      return;
    }
    if (mqttClient) {
      disconnectMqtt(true);
    }
    demoActive = true;
    demoAuto = true;
    ui.btnDemo.classList.add('active');
    ui.btnDemoText.textContent = 'Đang mô phỏng';
    ui.btnDemoAuto.classList.add('active');
    ui.demoBar.hidden = false;
    document.body.classList.add('demo-open');
    refreshConnectionBadge();

    syncDemoFromSliders();
    clearInterval(demoTimer);
    demoTimer = setInterval(runDemoTick, 1600);
    appendLog('Đã bật chế độ Mô phỏng 4 cảm biến.', 'sys');
  }

  function stopDemo() {
    demoActive = false;
    clearInterval(demoTimer);
    demoTimer = null;
    ui.btnDemo.classList.remove('active');
    ui.btnDemoText.textContent = 'Mô phỏng';
    ui.demoBar.hidden = true;
    document.body.classList.remove('demo-open');
    refreshConnectionBadge();
  }

  function setDemoSliders(t, h, c, g) {
    ui.simTemp.value = t;
    ui.simHum.value = h;
    ui.simCo2.value = c;
    ui.simGas.value = g;
    syncDemoFromSliders();
  }

  function syncDemoFromSliders() {
    const t = Number(ui.simTemp.value);
    const h = Number(ui.simHum.value);
    const c = Number(ui.simCo2.value);
    const g = Number(ui.simGas.value);

    ui.simLblTemp.textContent = `${t.toFixed(1)}°C`;
    ui.simLblHum.textContent = `${Math.round(h)}%`;
    ui.simLblCo2.textContent = `${Math.round(c)} ppm`;
    ui.simLblGas.textContent = `${Math.round(g)} ppm`;

    applyReading({ temp: t, hum: h, co2: c, gas: g, relay: state.relay }, 'Mô phỏng');
  }

  function runDemoTick() {
    if (!demoActive || !demoAuto) return;
    demoTick += 1;
    // Gently drift values around current slider position for lively realistic chart
    const drift = (cur, step, min, max) => {
      const next = cur + (Math.random() - 0.48) * step;
      return Math.max(min, Math.min(max, next));
    };

    const t = Number(drift(Number(ui.simTemp.value), 1.4, 15, 43).toFixed(1));
    const h = Math.round(drift(Number(ui.simHum.value), 3.5, 28, 92));
    const c = Math.round(drift(Number(ui.simCo2.value), 70, 400, 1600) / 10) * 10;
    const g = Math.round(drift(Number(ui.simGas.value), 45, 60, 880) / 10) * 10;

    setDemoSliders(t, h, c, g);
  }

  /* ------------------------------------------------------------------------
     Web Audio Danger Beep (Subtle & Muteable)
     ------------------------------------------------------------------------ */
  function playDangerBeep(urgent = false) {
    if (soundMuted) return;
    lastBeepTime = Date.now();
    try {
      if (!audioCtx) audioCtx = new (window.AudioContext || window.webkitAudioContext)();
      if (audioCtx.state === 'suspended') audioCtx.resume();

      const now = audioCtx.currentTime;
      const beeps = urgent ? [0, 0.18] : [0];
      beeps.forEach((offset) => {
        const osc = audioCtx.createOscillator();
        const gain = audioCtx.createGain();
        osc.type = 'sine';
        osc.frequency.setValueAtTime(urgent ? 940 : 760, now + offset);
        gain.gain.setValueAtTime(0.001, now + offset);
        gain.gain.exponentialRampToValueAtTime(0.08, now + offset + 0.02);
        gain.gain.exponentialRampToValueAtTime(0.0001, now + offset + 0.14);
        osc.connect(gain);
        gain.connect(audioCtx.destination);
        osc.start(now + offset);
        osc.stop(now + offset + 0.15);
      });
    } catch {
      // Audio playback blocked before user gesture
    }
  }

  /* ------------------------------------------------------------------------
     Logging, CSV Export & Toast
     ------------------------------------------------------------------------ */
  function appendLog(msg, type = 'rx') {
    const time = new Date().toLocaleTimeString('vi-VN');
    const div = document.createElement('div');
    div.className = `log-${type}`;
    div.textContent = `[${time}] ${msg}`;
    ui.serialLog.appendChild(div);
    while (ui.serialLog.childElementCount > 180) {
      ui.serialLog.removeChild(ui.serialLog.firstElementChild);
    }
    ui.serialLog.scrollTop = ui.serialLog.scrollHeight;
  }

  let toastTimer = null;
  function showToast(msg) {
    ui.toast.textContent = msg;
    ui.toast.classList.add('show');
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => ui.toast.classList.remove('show'), 3200);
  }

  function exportCsv() {
    if (state.csvRows.length === 0) {
      showToast('Chưa có dữ liệu đo để xuất CSV.');
      return;
    }
    const header = 'ThoiGian,NhietDo_C,DoAm_Pct,CO2_ppm,KhiGas_ppm,Relay\n';
    const body = state.csvRows
      .map((r) => `${r.time},${r.temp},${r.hum},${r.co2},${r.gas},${r.relay}`)
      .join('\n');
    const blob = new Blob(['\uFEFF' + header + body], { type: 'text/csv;charset=utf-8;' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `airguard-log-${new Date().toISOString().slice(0, 19).replace(/[:T]/g, '-')}.csv`;
    a.click();
    URL.revokeObjectURL(url);
    showToast(`Đã xuất ${state.csvRows.length} bản ghi CSV.`);
  }

  /* ------------------------------------------------------------------------
     Drawer & Event Bindings
     ------------------------------------------------------------------------ */
  function setDrawerOpen(open) {
    ui.drawer.classList.toggle('open', open);
    ui.drawer.setAttribute('aria-hidden', String(!open));
    ui.drawerBackdrop.hidden = !open;
  }

  function bindEvents() {
    ui.btnMqtt.addEventListener('click', () => setMqttModalOpen(true));
    ui.btnMqttModalClose.addEventListener('click', () => setMqttModalOpen(false));
    ui.mqttModalBackdrop.addEventListener('click', () => setMqttModalOpen(false));

    ui.mqttBrokerPreset.addEventListener('change', () => {
      ui.mqttCustomUrlWrap.hidden = ui.mqttBrokerPreset.value !== 'custom';
      updateMqttTopicPreviews();
    });
    ui.mqttCustomUrl.addEventListener('input', updateMqttTopicPreviews);
    ui.mqttDeviceId.addEventListener('input', updateMqttTopicPreviews);

    ui.btnGenDeviceId.addEventListener('click', () => {
      const rand = Math.floor(1000 + Math.random() * 9000);
      ui.mqttDeviceId.value = `stm32-esp32-${rand}`;
      updateMqttTopicPreviews();
    });

    ui.btnCopyEspConfig.addEventListener('click', async () => {
      const cleanId = getMqttTopics(ui.mqttDeviceId.value).id;
      const brokerHost = ui.mqttBrokerPreset.value === 'custom'
        ? (ui.mqttCustomUrl.value.trim().replace(/^wss?:\/\//, '').split(':')[0] || 'broker.emqx.io')
        : ui.mqttBrokerPreset.value.replace(/^wss?:\/\//, '').split(':')[0];
      const snippet =
        `#define MQTT_BROKER   "${brokerHost}"\n` +
        `#define MQTT_PORT     1883\n` +
        `#define DEVICE_ID     "${cleanId}"\n`;
      try {
        await navigator.clipboard.writeText(snippet);
        showToast('Đã copy 3 dòng cấu hình cho esp32_wifi_mqtt.ino!');
      } catch {
        showToast(`Mã thiết bị: ${cleanId} · Broker: ${brokerHost}`);
      }
    });

    ui.btnMqttDisconnect.addEventListener('click', () => {
      disconnectMqtt(false);
      setMqttModalOpen(false);
    });

    ui.mqttForm.addEventListener('submit', (e) => {
      e.preventDefault();
      mqttConfig.preset = ui.mqttBrokerPreset.value;
      mqttConfig.customUrl = ui.mqttCustomUrl.value.trim();
      mqttConfig.deviceId = getMqttTopics(ui.mqttDeviceId.value).id;
      mqttConfig.username = ui.mqttUser.value.trim();
      mqttConfig.password = ui.mqttPass.value;
      mqttConfig.autoConnect = ui.mqttAutoConnect.checked;
      saveMqttConfig();
      updateMqttTopicPreviews();
      setMqttModalOpen(false);
      connectMqtt();
    });

    ui.btnMqttTest.addEventListener('click', sendMqttTestPacket);

    ui.btnConnect.addEventListener('click', () => {
      if (isConnected) disconnectSerial(false);
      else connectSerial();
    });

    ui.btnRelay.addEventListener('click', () => {
      const next = state.relay ? 0 : 1;
      sendSerialCommand(`CMD:RELAY:${next}`);
    });

    ui.btnDemo.addEventListener('click', () => {
      if (demoActive) stopDemo();
      else startDemo();
    });

    ui.btnDemoClose.addEventListener('click', stopDemo);

    ui.btnDemoAuto.addEventListener('click', () => {
      demoAuto = !demoAuto;
      ui.btnDemoAuto.classList.toggle('active', demoAuto);
    });

    // Presets
    document.querySelectorAll('.demo-presets [data-preset]').forEach((btn) => {
      btn.addEventListener('click', () => {
        demoAuto = false;
        ui.btnDemoAuto.classList.remove('active');
        const p = btn.dataset.preset;
        if (p === 'safe')   setDemoSliders(26.5, 56, 480, 95);
        if (p === 'warn')   setDemoSliders(39.5, 78, 980, 460);
        if (p === 'danger') setDemoSliders(44.5, 92, 1650, 980);
        if (p === 'mix')    setDemoSliders(27.0, 88, 1020, 140);
      });
    });

    // Sliders
    [ui.simTemp, ui.simHum, ui.simCo2, ui.simGas].forEach((el) => {
      el.addEventListener('input', () => {
        demoAuto = false;
        ui.btnDemoAuto.classList.remove('active');
        syncDemoFromSliders();
      });
    });

    // Sound mute toggle
    ui.btnSound.addEventListener('click', () => {
      soundMuted = !soundMuted;
      ui.btnSound.setAttribute('data-muted', String(soundMuted));
      showToast(soundMuted ? 'Đã tắt âm thanh cảnh báo' : 'Đã bật âm thanh cảnh báo');
    });

    // Drawer open/close
    ui.btnDrawer.addEventListener('click', () => setDrawerOpen(true));
    ui.btnDrawerClose.addEventListener('click', () => setDrawerOpen(false));
    ui.drawerBackdrop.addEventListener('click', () => setDrawerOpen(false));

    // Drawer tabs
    document.querySelectorAll('.tab-btn').forEach((tab) => {
      tab.addEventListener('click', () => {
        document.querySelectorAll('.tab-btn').forEach((t) => t.classList.remove('active'));
        document.querySelectorAll('.drawer-panel').forEach((p) => p.classList.remove('active'));
        tab.classList.add('active');
        $(`tab-${tab.dataset.tab}`).classList.add('active');
      });
    });

    // Serial console form & actions
    ui.serialSendForm.addEventListener('submit', (e) => {
      e.preventDefault();
      sendSerialCommand(ui.serialInput.value);
      ui.serialInput.value = '';
    });

    ui.btnClearLog.addEventListener('click', () => {
      ui.serialLog.innerHTML = '';
      appendLog('Đã xóa nhật ký Serial.', 'sys');
    });

    ui.btnResetStats.addEventListener('click', () => {
      ['temp', 'hum', 'co2', 'gas'].forEach((k) => {
        state.stats[k] = { min: Infinity, max: -Infinity };
        state.history[k] = [];
        $(`min-${k}`).textContent = '--';
        $(`max-${k}`).textContent = '--';
        updateSparkline(k);
      });
      state.csvRows = [];
      showToast('Đã đặt lại thống kê Min/Max và biểu đồ.');
    });

    ui.btnExportCsv.addEventListener('click', exportCsv);

    // Threshold save / reset
    ui.btnSaveThresholds.addEventListener('click', () => {
      thresholds.temp.warn = Number($('th-temp-warn').value);
      thresholds.temp.danger = Number($('th-temp-danger').value);
      thresholds.temp.lowWarn = Number($('th-temp-low-warn').value);
      thresholds.temp.lowDanger = Number($('th-temp-low-danger').value);

      thresholds.hum.warn = Number($('th-hum-warn').value);
      thresholds.hum.danger = Number($('th-hum-danger').value);
      thresholds.hum.lowWarn = Number($('th-hum-low-warn').value);
      thresholds.hum.lowDanger = Number($('th-hum-low-danger').value);

      thresholds.co2.warn = Number($('th-co2-warn').value);
      thresholds.co2.danger = Number($('th-co2-danger').value);

      thresholds.gas.warn = Number($('th-gas-warn').value);
      thresholds.gas.danger = Number($('th-gas-danger').value);

      saveThresholdsToStorage();
      renderMeterZones();
      ['temp', 'hum', 'co2', 'gas'].forEach((k) => {
        if (state[k] !== null) renderMetric(k, state[k]);
      });
      showToast('Đã lưu ngưỡng cảnh báo mới!');
    });

    ui.btnDefaultThresholds.addEventListener('click', () => {
      thresholds = structuredClone(DEFAULT_THRESHOLDS);
      saveThresholdsToStorage();
      populateThresholdInputs();
      renderMeterZones();
      ['temp', 'hum', 'co2', 'gas'].forEach((k) => {
        if (state[k] !== null) renderMetric(k, state[k]);
      });
      showToast('Đã khôi phục ngưỡng mặc định.');
    });

    // Cute interactive bounce when clicking any chibi mascot
    document.querySelectorAll('.chibi-stage').forEach((stage) => {
      stage.addEventListener('click', () => {
        stage.classList.remove('boing');
        void stage.offsetWidth;
        stage.classList.add('boing');
        setTimeout(() => stage.classList.remove('boing'), 460);
      });
    });

    // Handle USB unplug cleanly
    if ('serial' in navigator) {
      navigator.serial.addEventListener('disconnect', (event) => {
        if (serialPort && event.target === serialPort) {
          appendLog('Cáp USB ESP32 đã bị rút ra.', 'err');
          showToast('Cáp USB ESP32 đã bị rút!');
          disconnectSerial(true);
        }
      });
    }
  }

  /* ------------------------------------------------------------------------
     Desktop Electron COM Port Picker Modal
     ------------------------------------------------------------------------ */
  function setComModalOpen(open) {
    ui.comModal.hidden = !open;
    ui.comModalBackdrop.hidden = !open;
  }

  function renderComPortList(ports) {
    ui.comPortList.innerHTML = '';
    if (!ports || ports.length === 0) {
      ui.comPortList.innerHTML =
        '<div class="com-port-empty">Chưa phát hiện cổng COM nào.<br>Hãy cắm cáp USB ESP32 vào máy tính — danh sách sẽ tự cập nhật.</div>';
      return;
    }

    ports.forEach((p) => {
      const btn = document.createElement('button');
      btn.type = 'button';
      btn.className = 'com-port-item';
      const left = document.createElement('div');
      const nameEl = document.createElement('div');
      nameEl.className = 'com-port-name';
      nameEl.textContent = p.portName || p.portId;
      const descEl = document.createElement('div');
      descEl.className = 'com-port-desc';
      descEl.textContent = p.displayName || 'USB Serial Device';
      left.appendChild(nameEl);
      left.appendChild(descEl);

      const actionEl = document.createElement('span');
      actionEl.className = 'chip chip-mix';
      actionEl.textContent = 'Chọn';

      btn.appendChild(left);
      btn.appendChild(actionEl);
      btn.addEventListener('click', () => {
        setComModalOpen(false);
        window.airguardDesktop?.selectSerialPort(p.portId);
      });
      ui.comPortList.appendChild(btn);
    });
  }

  function bindDesktopBridge() {
    if (!window.airguardDesktop) return;

    window.airguardDesktop.onSerialPickerOpen((ports) => {
      renderComPortList(ports);
      setComModalOpen(true);
    });

    window.airguardDesktop.onSerialPortsUpdated((ports) => {
      if (!ui.comModal.hidden) renderComPortList(ports);
    });

    const cancelCom = () => {
      setComModalOpen(false);
      window.airguardDesktop.selectSerialPort('');
    };
    ui.btnComModalClose.addEventListener('click', cancelCom);
    ui.btnComModalCancel.addEventListener('click', cancelCom);
    ui.comModalBackdrop.addEventListener('click', cancelCom);
  }

  /* ------------------------------------------------------------------------
     Init
     ------------------------------------------------------------------------ */
  function startFreshnessWatcher() {
    clearInterval(freshnessTimer);
    freshnessTimer = setInterval(() => {
      if (!isMqttConnected && !isConnected) return;
      if (lastPacketTimeMs === 0) {
        ui.lastUpdateText.textContent = isMqttConnected
          ? `Đã nối MQTT (${getMqttTopics().id}) · Đang chờ ESP32 gửi dữ liệu...`
          : 'Đã nối cổng COM · Đang chờ ESP32 gửi dữ liệu...';
        return;
      }
      const secAgo = Math.floor((Date.now() - lastPacketTimeMs) / 1000);
      const timeStr = new Date(lastPacketTimeMs).toLocaleTimeString('vi-VN');
      if (secAgo <= 5) {
        ui.lastUpdateText.textContent = `Trực tiếp từ ${lastPacketSource} · lúc ${timeStr}`;
      } else if (secAgo < 15) {
        ui.lastUpdateText.textContent = `Nhận từ ${lastPacketSource} (${secAgo}s trước · ${timeStr})`;
      } else {
        ui.lastUpdateText.textContent = `Chưa thấy gói mới từ ${lastPacketSource} (${secAgo}s trước) — kiểm tra nguồn/WiFi ESP32`;
      }
    }, 1000);
  }

  function init() {
    renderMeterZones();
    populateThresholdInputs();
    syncMqttFormFromConfig();
    bindDesktopBridge();
    bindEvents();
    refreshConnectionBadge();
    startFreshnessWatcher();
    appendLog('Hệ thống sẵn sàng — tự động kết nối Internet MQTT để cập nhật thời gian thực.', 'sys');
    if (mqttConfig.autoConnect) {
      connectMqtt();
    }
  }

  init();
})();
