'use strict';

const API = '';
const REFRESH_MS = 3000;
const HISTORY_KEY = 'iotrafParkingControlDistanceV2';
const MAX_POINTS = 60;
const $ = (id) => document.getElementById(id);

let distanceHistory = loadHistory();
let lastState = null;
let refreshInProgress = false;
let latestStatus = null;

function loadHistory() {
  try {
    const data = JSON.parse(localStorage.getItem(HISTORY_KEY) || '[]');
    return Array.isArray(data)
      ? data.filter(p => Number.isFinite(Number(p.distance)) && Number.isFinite(Number(p.time))).slice(-MAX_POINTS)
      : [];
  } catch {
    return [];
  }
}

function storeHistory() {
  try { localStorage.setItem(HISTORY_KEY, JSON.stringify(distanceHistory.slice(-MAX_POINTS))); }
  catch { /* Dashboard still works without localStorage. */ }
}

function escapeHtml(value) {
  return String(value ?? '').replace(/[&<>"']/g, char => ({
    '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'
  })[char]);
}

function stateText(state) {
  return ({
    SLOBODNO: 'Slobodno',
    ULAZI: 'Vozilo ulazi',
    ZAUZETO: 'Zauzeto',
    IZLAZI: 'Vozilo izlazi'
  })[state] || state || 'Nema podataka';
}

function stateClass(state) {
  return ({
    SLOBODNO: 'free',
    ULAZI: 'entering',
    ZAUZETO: 'occupied',
    IZLAZI: 'leaving'
  })[state] || 'empty';
}

function formatDuration(seconds) {
  const value = Math.max(0, Math.floor(Number(seconds) || 0));
  const hours = Math.floor(value / 3600);
  const minutes = Math.floor((value % 3600) / 60);
  const rest = value % 60;
  if (hours) return `${hours} h ${minutes} min`;
  if (minutes) return `${minutes} min ${rest} s`;
  return `${rest} s`;
}

function formatTime(value) {
  if (!value) return '—';
  const date = new Date(value);
  if (Number.isNaN(date.getTime())) return '—';
  return date.toLocaleString('sr-RS', { day: '2-digit', month: '2-digit', hour: '2-digit', minute: '2-digit', second: '2-digit' });
}

function formatClock(value = new Date()) {
  return value.toLocaleTimeString('sr-RS', { hour: '2-digit', minute: '2-digit', second: '2-digit' });
}

function setConnection(online) {
  $('connectionDot').className = `connection-dot ${online ? 'online' : 'offline'}`;
  $('connectionText').textContent = online ? 'Backend povezan' : 'Backend nedostupan';
}

function setStateBadge(state) {
  const type = stateClass(state);
  const badge = $('stateBadge');
  badge.className = `state-tag state-${type}`;
  badge.innerHTML = `<i></i>${escapeHtml(stateText(state).toLocaleUpperCase('sr-RS'))}`;
}

function setScene(state, gateOpen) {
  const scene = $('garageScene');
  const type = stateClass(state);
  scene.className = `garage-scene state-${type}`;
  $('barrierVisual').classList.toggle('gate-open', Boolean(gateOpen));

  const messages = {
    SLOBODNO: 'Parking mesto je slobodno',
    ULAZI: 'Vozilo prolazi kroz rampu',
    ZAUZETO: 'Vozilo je parkirano',
    IZLAZI: 'Vozilo napušta parking'
  };
  $('sceneMessage').textContent = messages[state] || 'Čeka se signal kontrolera…';

  if (state !== lastState && lastState !== null) {
    scene.classList.remove('state-change');
    void scene.offsetWidth;
    scene.classList.add('state-change');
  }
  lastState = state;
}

function renderStatus(statuses, summary) {
  $('totalDevices').textContent = summary.totalDevices ?? statuses.length;
  $('occupiedDevices').textContent = summary.occupiedDevices ?? 0;
  $('freeDevices').textContent = summary.freeDevices ?? 0;
  $('openGates').textContent = summary.openGates ?? 0;
  $('onlineDevices').textContent = summary.onlineDevices ?? 0;

  if (!statuses.length) {
    latestStatus = null;
    $('stateValue').textContent = 'Nema podataka';
    $('deviceName').textContent = 'IoTRaf kontroler · čeka se uređaj';
    $('irValue').textContent = '—';
    $('distanceValue').textContent = '—';
    $('gateValue').textContent = '—';
    $('deviceOnline').textContent = 'Nije povezan';
    $('deviceOnline').className = 'bad';
    $('deviceLastSeen').textContent = '—';
    $('currentCost').textContent = '0';
    $('currentDuration').textContent = '—';
    $('priceRate').textContent = '—';
    $('lastDuration').textContent = '—';
    $('lastCost').textContent = '—';
    $('conditionIcon').textContent = 'P';
    setStateBadge(null);
    setScene(null, false);
    return;
  }

  const status = statuses[0];
  latestStatus = status;
  const state = status.state;
  $('stateValue').textContent = stateText(state);
  $('deviceName').textContent = status.deviceId || 'IoTRaf kontroler';
  $('irValue').textContent = status.irDetected ? 'Vozilo detektovano' : 'Nema detekcije';
  $('distanceValue').textContent = Number(status.distanceCm) >= 900 ? 'Nema odjeka' : `${Number(status.distanceCm).toFixed(1)} cm`;
  $('gateValue').textContent = status.gateOpen ? 'Otvorena' : 'Zatvorena';
  $('gateValue').className = status.gateOpen ? 'warn' : 'good';
  $('deviceOnline').textContent = status.online ? 'Online' : 'Offline';
  $('deviceOnline').className = status.online ? 'good' : 'bad';
  $('deviceLastSeen').textContent = formatTime(status.lastReportedAt);
  $('currentCost').textContent = Number(status.currentCostRsd ?? 0).toLocaleString('sr-RS');
  $('currentDuration').textContent = state === 'ZAUZETO' ? formatDuration(status.currentSessionSeconds) : '—';
  $('priceRate').textContent = `${status.pricePerIntervalRsd ?? 10} RSD / min`;
  $('lastDuration').textContent = status.lastSessionSeconds ? formatDuration(status.lastSessionSeconds) : '—';
  $('lastCost').textContent = status.lastSessionSeconds ? `${status.lastSessionCostRsd ?? 0} RSD` : '—';
  $('conditionIcon').textContent = state === 'ZAUZETO' ? '●' : state === 'SLOBODNO' ? 'P' : '↗';

  setStateBadge(state);
  setScene(state, status.gateOpen);

  if (Number.isFinite(Number(status.distanceCm)) && Number(status.distanceCm) < 900) {
    distanceHistory.push({ time: Date.now(), distance: Number(status.distanceCm) });
    distanceHistory = distanceHistory.slice(-MAX_POINTS);
    storeHistory();
    drawDistanceChart();
    $('chartCurrent').textContent = Number(status.distanceCm).toFixed(1);
  }
}

function eventIcon(type) {
  if (type === 'GATE_OPENED' || type === 'GATE_CLOSED') return { icon: '↥', cls: 'gate' };
  if (type === 'SESSION_FINISHED') return { icon: '✓', cls: 'finish' };
  if (type === 'STATE_CHANGED') return { icon: '↔', cls: 'state' };
  return { icon: '●', cls: '' };
}

function eventTitle(type) {
  return ({
    DEVICE_ONLINE: 'Kontroler se povezao',
    STATE_CHANGED: 'Promena stanja parkinga',
    GATE_OPENED: 'Rampa je podignuta',
    GATE_CLOSED: 'Rampa je spuštena',
    SESSION_FINISHED: 'Parkiranje završeno'
  })[type] || type || 'Događaj';
}

function renderEvents(events) {
  const list = $('eventsList');
  $('eventCount').textContent = `${events.length} DOGAĐAJA`;

  if (!events.length) {
    list.innerHTML = '<div class="activity-empty">Još nema zabeleženih aktivnosti.</div>';
    return;
  }

  list.innerHTML = events.slice(0, 12).map(event => {
    const visual = eventIcon(event.eventType);
    const amount = event.eventType === 'SESSION_FINISHED' ? ` · ${Number(event.costRsd || 0).toLocaleString('sr-RS')} RSD` : '';
    return `
      <div class="activity-item">
        <span class="activity-icon ${visual.cls}">${visual.icon}</span>
        <div class="activity-copy">
          <strong>${escapeHtml(eventTitle(event.eventType))}</strong>
          <span>${escapeHtml(event.description || stateText(event.state))}${amount}</span>
        </div>
        <time class="activity-time">${escapeHtml(formatTime(event.createdAt))}</time>
      </div>`;
  }).join('');
}

function drawDistanceChart() {
  const canvas = $('distanceChart');
  const empty = $('chartEmpty');
  if (!canvas) return;

  const rect = canvas.getBoundingClientRect();
  const width = Math.max(280, rect.width);
  const height = Math.max(150, rect.height);
  const dpr = Math.min(window.devicePixelRatio || 1, 2);
  canvas.width = Math.round(width * dpr);
  canvas.height = Math.round(height * dpr);

  const ctx = canvas.getContext('2d');
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
  ctx.clearRect(0, 0, width, height);

  const points = distanceHistory.slice(-MAX_POINTS);
  if (!points.length) {
    empty.classList.remove('hidden');
    $('chartSamples').textContent = '0 merenja';
    return;
  }
  empty.classList.add('hidden');

  const pad = { left: 34, right: 12, top: 12, bottom: 26 };
  const plotW = width - pad.left - pad.right;
  const plotH = height - pad.top - pad.bottom;
  const maxDistance = Math.max(40, Math.ceil(Math.max(...points.map(p => p.distance)) / 10) * 10);
  const minDistance = 0;
  const y = value => pad.top + plotH - ((value - minDistance) / (maxDistance - minDistance)) * plotH;
  const x = index => pad.left + (points.length === 1 ? plotW / 2 : index / (points.length - 1)) * plotW;

  ctx.font = '9px "DM Mono", monospace';
  ctx.textBaseline = 'middle';
  ctx.textAlign = 'right';
  ctx.fillStyle = '#9ba7a3';

  for (let tick = 0; tick <= 4; tick++) {
    const value = (maxDistance / 4) * tick;
    const py = y(value);
    ctx.strokeStyle = '#e9eeeb';
    ctx.lineWidth = 1;
    ctx.beginPath(); ctx.moveTo(pad.left, py); ctx.lineTo(width - pad.right, py); ctx.stroke();
    ctx.fillText(`${Math.round(value)}`, pad.left - 8, py);
  }

  if (maxDistance >= 15) {
    const thresholdY = y(15);
    ctx.save();
    ctx.setLineDash([4, 4]);
    ctx.strokeStyle = '#e7a44d';
    ctx.beginPath(); ctx.moveTo(pad.left, thresholdY); ctx.lineTo(width - pad.right, thresholdY); ctx.stroke();
    ctx.restore();
  }

  const coords = points.map((point, index) => ({ x: x(index), y: y(point.distance) }));
  if (coords.length > 1) {
    const fill = ctx.createLinearGradient(0, pad.top, 0, pad.top + plotH);
    fill.addColorStop(0, 'rgba(167, 200, 58, .20)');
    fill.addColorStop(1, 'rgba(167, 200, 58, 0)');
    ctx.beginPath();
    ctx.moveTo(coords[0].x, pad.top + plotH);
    coords.forEach(point => ctx.lineTo(point.x, point.y));
    ctx.lineTo(coords[coords.length - 1].x, pad.top + plotH);
    ctx.closePath();
    ctx.fillStyle = fill;
    ctx.fill();
  }

  ctx.beginPath();
  coords.forEach((point, index) => index ? ctx.lineTo(point.x, point.y) : ctx.moveTo(point.x, point.y));
  ctx.strokeStyle = '#91b533';
  ctx.lineWidth = 2.5;
  ctx.lineJoin = 'round';
  ctx.lineCap = 'round';
  ctx.stroke();

  const last = coords[coords.length - 1];
  ctx.beginPath(); ctx.arc(last.x, last.y, 4, 0, Math.PI * 2);
  ctx.fillStyle = '#f8faf9'; ctx.fill();
  ctx.strokeStyle = '#91b533'; ctx.lineWidth = 2.5; ctx.stroke();

  ctx.fillStyle = '#9ba7a3';
  ctx.textAlign = 'left';
  ctx.textBaseline = 'alphabetic';
  ctx.fillText(formatClock(new Date(points[0].time)), pad.left, height - 6);
  ctx.textAlign = 'right';
  ctx.fillText(formatClock(new Date(points[points.length - 1].time)), width - pad.right, height - 6);
  $('chartSamples').textContent = `${points.length} merenja`;
}

async function fetchJson(url) {
  const response = await fetch(`${API}${url}`, { cache: 'no-store' });
  if (!response.ok) throw new Error(`${url}: HTTP ${response.status}`);
  return response.json();
}

async function refresh() {
  if (refreshInProgress) return;
  refreshInProgress = true;
  try {
    const [statuses, summary, events] = await Promise.all([
      fetchJson('/api/parking/status'),
      fetchJson('/api/parking/summary'),
      fetchJson('/api/parking/events')
    ]);
    setConnection(true);
    renderStatus(statuses, summary);
    renderEvents(events);
    $('lastRefresh').textContent = formatClock();
  } catch (error) {
    setConnection(false);
    console.error('Greška pri osvežavanju parking dashboarda:', error);
  } finally {
    refreshInProgress = false;
  }
}

$('refreshButton').addEventListener('click', refresh);
window.addEventListener('resize', drawDistanceChart);
$('currentDate').textContent = new Date().toLocaleDateString('sr-RS', { weekday: 'short', day: '2-digit', month: 'short', year: 'numeric' });

drawDistanceChart();
refresh();
setInterval(refresh, REFRESH_MS);
