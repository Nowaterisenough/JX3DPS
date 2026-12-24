const $ = (s, p = document) => p.querySelector(s),
  $$ = (s, p = document) => [...p.querySelectorAll(s)]
const esc = (x) =>
  String(x ?? '').replace(
    /[&<>"']/g,
    (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c],
  )
const f = (n, d = 0) =>
  n == null ? '—' : n.toLocaleString('en-US', { minimumFractionDigits: d, maximumFractionDigits: d })
const plus = (n, d = 0) => (n == null ? '—' : (n > 0 ? '+' : '') + f(n, d))
const pct = (a, b) => (b ? plus((a / b - 1) * 100, 2) + '%' : '—')
const time = (s) => [Math.floor(s / 60), Math.floor(s % 60)].map((v) => String(v).padStart(2, '0')).join(':')
const fmt = (s) => time(s) + '.' + String(Math.floor((s % 1) * 1000)).padStart(3, '0')
const ic = (n, size = 16) =>
  `<svg width="${size}" height="${size}" class="icon" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${SVG[n] || ''}</svg>`
const btn = (a, html, c = '', tip = '', extra = '') =>
  `<button type="button" class="${c}" data-a="${a}" ${tip ? 'data-tip="' + esc(tip) + '" aria-label="' + esc(tip) + '"' : ''} ${extra}>${html}</button>`
const ib = (a, n, tip, size = 16) => btn(a, ic(n, size), 'ib', tip)
function img(k, size = 25, c = '') {
  if (art[k])
    return `<img draggable="false" alt="" class="ico ${c}" width="${size}" height="${size}" src="data:image/png;base64,${art[k]}">`
  const cell = supportSheet[k]
  if (cell != null)
    return `<i class="ico supportSheet ${c}" style="width:${size}px;height:${size}px;background-position:${((cell % 16) / 15) * 100}% ${(Math.floor(cell / 16) / 14) * 100}%"></i>`
  const i = sheet[k]
  if (i == null) return ic('Sparkles', size * 0.76)
  return `<i class="ico sheet ${c}" style="width:${size}px;height:${size}px;background-position:${((i % 24) * 100) / 23}% ${(Math.floor(i / 24) * 100) / 43}%"></i>`
}
const face = (p, n = 34) => img(DB[p.code].id, n, 'face')
function skillIcon(p, name, n = 24) {
  let s = name.replace('(DOT)', '')
  const d = SK[p.code] || {}
  while (s) {
    const id = (d[s] || SK.common?.[s])?.Icon
    if (id && (art[id] || sheet[id] != null)) return img(id, n)
    if (!s.includes('·')) break
    s = s.slice(0, s.lastIndexOf('·'))
  }
  return face(p, n)
}
const groupNames = ['一队', '二队', '三队', '四队', '五队']
const hues = ['#51dfc1', '#73adff', '#afa3ff', '#e9b675', '#de8ba1', '#74c9ee', '#f0a47e', '#89d5ba']
const navNames = ['团队编排', '增益分析', '战斗回放', '技能与资源'],
  navIcons = ['LayoutGrid', 'ChartNoAxesCombined', 'History', 'ChartSpline']
const roleIcon = { tank: 'Shield', heal: 'HeartPulse', dps: 'Swords' }
const typeTag = (p) =>
  `<span class="role ${DB[p.code].role}">${ic(roleIcon[DB[p.code].role], 14)}${roleNames[DB[p.code].role]}</span>`
const logo = `<div class="brand"><svg width="35" height="30" viewBox="0 0 38 32" fill="currentColor"><path d="M1 25 10 9l7-3L6 25Z" opacity=".55"/><path d="M9 25 21 4l8-3L15 25Z"/><path d="M18 25 27 9h7l-9 16Z" opacity=".78"/><path d="M1 28h23L16 31H0Z" opacity=".7"/></svg><b>JX3<span>DPS</span></b></div>`
let team = makeTeam(3),
  result,
  active = 1,
  tab = 0,
  trackFilter = 0,
  busy = '',
  progress = 0,
  job = null,
  worker,
  toastTimer
let historyList = [],
  undoList = [],
  saved = [],
  sourceSort = 'gain',
  impact = null,
  seq = 0,
  playTime = 0,
  playTimer,
  focusId = 0,
  manual = false
const key = 'jx3dps.raid50.v2'
const dlg = $('#dlg')
const fingerprint = (t) => JSON.stringify({ ...t, title: '' })
const current = () => result?.tag === fingerprint(team)
const report = () => (current() ? result.value : null)
const info = (id) => report()?.data[id]
const nameAt = (i, t = team) => titleOf(t.party[i])
const lookup = (id, t = team) => t.party.find((m) => m.id === id)
const option = (name, v, cur) =>
  `<option value="${esc(v)}" ${v === cur ? 'selected' : ''}>${esc(name)}</option>`
const switcher = (a, v, tip) =>
  btn(a, '<i></i>', 'switch ' + (v ? 'active' : ''), tip, 'role="switch" aria-checked="' + !!v + '"')
const tabs = (a, names, k) =>
  `<div class="segments">${names.map((s, i) => btn(a + '-' + i, s, i === k ? 'active' : '')).join('')}</div>`
function toast(s) {
  const el = $('#toast')
  el.textContent = s
  if (dlg.open) dlg.append(el)
  else document.body.append(el)
  requestAnimationFrame(() => el.classList.add('show'))
  clearTimeout(toastTimer)
  toastTimer = setTimeout(() => el.classList.remove('show'), 2600)
}
const dismiss = () => {
  if (dlg.open) dlg.close()
  document.body.append($('#toast'))
  dlg.innerHTML = ''
  $('#tip').hidden = true
}
function pop(title, html, foot = '', width = 520) {
  document.body.append($('#toast'))
  $('#tip').hidden = true
  dlg.style.width = width + 'px'
  dlg.innerHTML = `<div class="dialogTitle"><h2>${title}</h2><span class="fill"></span>${ib('close', 'X', '关闭', 18)}</div><div class="inside">${html}</div>${foot ? '<div class="foot">' + foot + '</div>' : ''}`
  if (!dlg.open) dlg.showModal()
}
const confirmBtn = (a, label = '应用') => btn('close', '取消', 'button') + btn(a, label, 'button primary')
function saveFile(name, value) {
  const a = document.createElement('a')
  a.href = URL.createObjectURL(new Blob([value], { type: 'application/json' }))
  a.download = name
  a.click()
  setTimeout(() => URL.revokeObjectURL(a.href), 2000)
}
function change(fn, reset = false) {
  if (busy) cancelRun(false)
  undoList.push({ t: copy(team), i: active })
  if (undoList.length > 24) undoList.shift()
  fn()
  if (reset) {
    tab = 0
    active = 4
    trackFilter = 0
  }
  playTime = focusId = 0
  auditSkill = ''
  impact = null
  dismiss()
  if (!current()) result = historyList.find((h) => h.tag === fingerprint(team)) || result
  render()
}
function createWorker() {
  const u = URL.createObjectURL(new Blob([workerCode], { type: 'text/javascript' }))
  const notify = ({ data: d }) => {
    if (d.type === 'progress') {
      progress = d.n / d.rounds
      showProgress()
      return
    }
    if (d.type === 'ready') return
    if (d.type === 'debug') {
      debugDone(d)
      return
    }
    if (d.type === 'error') {
      if (d.action && (d.token !== debugToken || !$('#macro'))) return
      if (d.action && $('#debugInfo')) {
        $('#debugInfo').textContent = d.message
        $('#debugInfo').classList.add('bad')
        return
      }
      busy = ''
      job = null
      render()
      pop('运行失败', `<p class="bad">${esc(d.message)}</p>`, btn('close', '返回', 'button'))
      return
    }
    if (!job || d.type !== job.type || !d.result) return
    busy = ''
    if (d.type === 'impact') {
      impact = { omit: d.omit, value: d.result }
      job = null
      render()
      impactView()
      return
    }
    const old = result
    result = { tag: fingerprint(team), t: copy(team), value: d.result, id: ++seq }
    historyList.unshift(result)
    historyList = historyList.slice(0, 6)
    impact = null
    playTime = focusId = 0
    const initial = job?.initial
    job = null
    render()
    if (!initial) {
      animateDps(old?.value.team || 0, result.value.team)
      toast((d.result.rounds === 1 ? '单场' : '批量') + '运行完成 · ' + f(d.result.rounds) + ' 场')
    }
  }
  const fail = (e) => {
    busy = ''
    render()
    toast('内核加载失败，请使用支持 WebAssembly 的浏览器')
    console.error(e.message)
    URL.revokeObjectURL(u)
  }
  worker = poolFor(u, notify, fail)
}
function run(count, omit = '', initial = false) {
  if (busy) return
  if (!team.party.some(isD)) {
    toast('至少需要一名输出成员')
    return
  }
  dismiss()
  clearInterval(playTimer)
  playTimer = null
  progress = 0
  busy = omit ? 'impact' : 'run'
  job = { type: busy, t: team, rounds: count, omit, initial }
  worker.postMessage(job)
  $('#controls').innerHTML = tools()
  showProgress()
}
function cancelRun(draw = true) {
  worker.terminate()
  URL.revokeObjectURL(worker.url)
  worker = null
  createWorker()
  busy = ''
  job = null
  if (draw) render()
}
function showProgress() {
  if ($('#progress')) {
    $('#progress').style.setProperty('--progress', progress * 100 + '%')
    $('#progress b').textContent =
      (busy === 'impact' ? '收益复算' : '团队模拟') + '　' + f(progress * 100) + '%'
  }
}
function animateDps(from, to) {
  const n = $('#dps'),
    start = performance.now()
  if (!n || matchMedia('(prefers-reduced-motion:reduce)').matches) return
  const step = (now) => {
    let u = Math.min(1, (now - start) / 420)
    n.textContent = f(to + (from - to) * (1 - u) ** 4)
    if (u < 1 && n.isConnected) requestAnimationFrame(step)
  }
  requestAnimationFrame(step)
}
function header() {
  return `<header>${logo}${location.protocol === 'file:' ? '' : '<a class="text" href="./index.html">单人模拟</a>'}<i class="vline"></i><nav>${navNames.map((n, i) => btn('tab-' + i, ic(navIcons[i], 17) + n, i === tab ? 'active' : '')).join('')}<i style="--page:${tab}"></i></nav><span class="fill"></span>${btn('rules', ic('BookOpen', 15) + '苍生铸世', 'text', '查看计算规则与未计入项')}<i class="vline"></i>${btn('history', ic('Clock3', 16) + '运行记录', 'text')}${ib('files', 'FolderOpen', '导入、导出和保存方案', 19)}</header>`
}
function tools() {
  return `<div class="plan">${btn('plans', ic('UsersRound', 19) + `<b>${esc(team.title)}</b>` + ic('ChevronDown', 15), 'planBtn')}<i class="vline"></i>${ib('save', 'Save', '保存方案', 17)}${undoList.length ? ib('undo', 'Undo2', '撤销上次调整', 17) : ''}</div><span class="fill"></span>${busy ? `<div id="progress"><b></b></div>${btn('cancel', ic('Square', 13) + '取消运行', 'button')}` : `<div class="params">${btn('params-level', ic('Target') + team.level + ' 级首领')}${btn('params-sec', ic('Timer') + team.sec + ' 秒')}${btn('params-count', ic('Layers', 15) + f(team.count) + ' 场')}${ib('params-seed', 'SlidersHorizontal', '战斗参数', 17)}</div>${btn('single', ic('CirclePlay', 16) + '单场运行', 'button')}${btn('run', ic('Play', 15) + '批量运行 <kbd>F5</kbd>', 'button primary')}`}`
}
function render() {
  clearInterval(playTimer)
  playTimer = null
  $('#tip').hidden = true
  $('#app').innerHTML =
    header() +
    '<div id="controls">' +
    tools() +
    '</div>' +
    (!tab ? teamView() : tab === 1 ? analysisView() : tab === 3 ? auditView() : replayView())
  if (busy) showProgress()
  if (tab === 2 && report()) seek(playTime)
  if (tab === 3 && report()) updateAudit(auditFrame)
}
function graph(r, width = 340, h = 90) {
  if (!r) return '<div class="empty">运行后显示首场伤害曲线</div>'
  let n = Math.min(team.sec, 64),
    values = Array.from({ length: n }, () => 0)
  for (const [frame, id, name, d] of r.events)
    values[Math.min(n - 1, Math.floor((frame * n) / (team.sec * 16)))] += (d * n) / team.sec
  const top = Math.max(...values, 1) * 1.12,
    pts = values.map((v, i) => [(width * i) / Math.max(1, n - 1), h - (h * v) / top])
  let p = 'M0 ' + pts[0][1]
  for (let i = 1; i < pts.length; i++) {
    let [a, b] = pts[i - 1],
      [c, d] = pts[i],
      m = (c + a) / 2
    p += ' C' + m + ' ' + b + ' ' + m + ' ' + d + ' ' + c + ' ' + d
  }
  return `<div class="graph"><svg viewBox="0 0 ${width} ${h}" preserveAspectRatio="none">
 <defs><linearGradient id="fade" x2="0" y2="1"><stop stop-color="#36dec0" stop-opacity=".36"/><stop offset="1" stop-color="#36dec0" stop-opacity=".01"/></linearGradient></defs>
 <path d="M0 ${h * 0.25}h${width}M0 ${h * 0.62}h${width}M0 ${h - 1}h${width}" stroke="#829fb4" stroke-opacity=".19" stroke-width="1" stroke-dasharray="3 4"/>
 <path d="${p}V${h}H0Z" fill="url(#fade)"/><path d="${p}" fill="none" vector-effect="non-scaling-stroke" stroke="#56e2c4" stroke-width="1.85" stroke-linecap="round" stroke-linejoin="round"/></svg>
 <div class="bars">${values.map((v, i) => `<i data-a="jump-${i / n}" data-tip="${time((team.sec * i) / n)}　${f(v)} DPS"></i>`).join('')}</div>${tab === 2 ? '<i class="cursor"></i>' : ''}</div><div class="ticks">${[0, 0.25, 0.5, 0.75, 1].map((v) => '<span>' + time(team.sec * v) + '</span>').join('')}</div>`
}
