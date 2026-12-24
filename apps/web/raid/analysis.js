function noResults() {
  return `<main class="screen"><section class="panel empty">${result ? '配置已修改，请重新运行' : '运行后查看结果'}${btn('single', ic('CirclePlay') + '单场运行', 'button primary')}</section></main>`
}
let onlyDuplicates = false
function analysisView() {
  const r = report()
  if (!r) return noResults()
  const members = team.party
    .filter(isD)
    .map((p) => ({ m: p, ...r.data[p.id] }))
    .sort((a, b) => (sourceSort === 'gain' ? b.dps - b.base - a.dps + a.base : b.dps - a.dps))
  const cap = members.reduce((v, o) => Math.max(v, o.dps), 0)
  const rows = r.display.filter((v) => !onlyDuplicates || v.overlap > 0 || !v.dst.length)

  return `<main class="reports"><section class="panel">
 <div class="heading"><h2>成员收益 <em>${r.rounds} 场</em></h2><span class="fill"></span>${btn('verify', ic('BadgeCheck', 16) + '数据核对', 'text')}${btn('download', ic('Download', 15) + '导出', 'text')}</div>
 <div class="reportline gray"><span>成员</span><span>无团辅</span>${btn('by-dps', '模拟秒伤' + ic('ArrowDown', 12), sourceSort === 'dps' ? 'accent' : '')}${btn('by-gain', '团辅收益' + ic('ArrowDown', 12), sourceSort === 'gain' ? 'accent' : '')}<span>提升</span></div>
 <div class="scroll">${members.map(({ m, dps, base }) => btn('target-' + m.id, `<span class="row">${face(m, 27)}<span>${esc(titleOf(m))}<small>${groupNames[group(slotOf(team, m))]} · ${DB[m.code].kind}</small></span></span><span>${f(base)}</span><b class="ranked">${f(dps)}<i style="width:${(100 * dps) / cap}%"></i></b><b class="good">${plus(dps - base)}</b><span>${pct(dps, base)}</span>`, 'reportline')).join('')}</div>
 <div class="reportline total"><b>团队合计</b><span>${f(r.base)}</span><b>${f(r.team)}</b><b class="good">${plus(r.team - r.base)}</b><b>${pct(r.team, r.base)}</b></div>
 </section><section class="panel">
 <div class="heading"><h2>增益来源</h2><span class="fill"></span>${btn('duplicates', ic('ListFilter', 15) + (onlyDuplicates ? '显示全部' : '仅看重叠与失效'), onlyDuplicates ? 'text accent' : 'text')}</div>
 <div class="effectline gray"><span>增益</span><span>来源</span><span>受益</span><span>覆盖率</span><span>重叠时间</span><span>收益</span></div>
 <div class="scroll">${rows.map((r) => `<div class="effectline">${btn('effect-' + r.id, img(r.pic, 22) + r.name)}${r.parts ? btn('effect-' + r.id, r.source, 'text') : btn('source-' + r.who, esc(r.source || nameAt(r.src)), '', '复算该成员提供的全部增益')}<span>${r.dst.length && r.spans.length ? r.dst.length + ' 人' : '未生效'}</span><span>${r.instant ? '瞬时' : f(100 * r.avg, 1) + '%'}</span><span class="${r.overlap ? 'warn' : ''}">${r.overlap ? f(r.overlap, 1) + ' 秒' : '—'}</span>${btn('impact-' + r.id, '复算', 'text accent')}</div>`).join('') || '<div class="empty">无符合条件的增益</div>'}</div><div class="note">按受益人统计首场重叠时间。覆盖率按适用输出成员和场次取平均。</div>
 </section></main>`
}
function impactView() {
  const a = report(),
    b = impact.value,
    [id, k] = impact.omit.split(':'),
    r = [...a.display, ...a.rows].find((v) => v.id === impact.omit),
    m = lookup(+id)
  const name =
    k === 'formation'
      ? formations[m.code].name
      : k === '*'
        ? titleOf(m) + '提供的增益'
        : r?.name || '同名增益'
  const changed = team.party
    .filter(isD)
    .map((m) => ({ m, v: a.data[m.id].dps, w: b.data[m.id].dps }))
    .sort((a, b) => b.v - b.w - (a.v - a.w))
  const delta = a.team - b.team
  const line = (name, v, w) =>
    `<div class="impactLine"><span>${name}</span><b>${f(v, 1)}</b><b>${f(w, 1)}</b><b class="${v < w ? 'bad' : 'good'}">${plus(v - w, 1)}</b></div>`
  pop(
    '收益复算 · ' + esc(name),
    `<div class="pairNote">${id === 'all' ? '全部来源' : esc(titleOf(m)) + ' · ' + groupNames[group(slotOf(team, m))]}　${a.rounds} 场同种子对照</div>
 <div class="impactLine gray"><span>成员</span><span>当前秒伤</span><span>移除后</span><span>净收益</span></div>
 ${line('团队合计', a.team, b.team)}
 <div class="impactBody">${
   changed
     .filter((v) => v.v !== v.w)
     .map((o) =>
       line(esc(titleOf(o.m)) + '<small> · ' + groupNames[group(slotOf(team, o.m))] + '</small>', o.v, o.w),
     )
     .join('') || '<div class="empty">移除后秒伤不变。可检查覆盖范围和同名增益。</div>'
 }</div>
 <p class="hint">${id === 'all' ? '移除全部来源的同名增益' : '只移除此来源的' + (k === '*' ? '全部外部增益与阵眼' : k === 'formation' ? '本队阵法' : '指定增益')}，保留成员自身循环。单项收益包含与其他增益的相互影响，不能直接相加。</p>`,
    btn('close', '完成', 'button primary'),
    622,
  )
}
function detail(id) {
  const p = lookup(id),
    o = info(id)
  if (!o) {
    toast('请先运行当前配置')
    return
  }
  const sk = Object.values(o.skills).sort((a, b) => b.d - a.d)
  const tags = report().display.filter((r) => r.dst.includes(id) && r.spans.length)
  pop(
    face(p, 28) + esc(titleOf(p)) + ' · ' + groupNames[group(slotOf(team, p))],
    `<div class="mini"><span>个人秒伤<b>${f(o.dps, 1)}</b></span><span>无团辅<b>${f(o.base, 1)}</b></span><span>团辅收益<b class="good">${plus(o.dps - o.base, 1)}</b></span></div>
 <div class="tagList">${tags.map((r) => btn('effect-' + r.id, img(r.pic, 20) + r.name, 'tag', (r.source || nameAt(r.src)) + ' · ' + r.kindText)).join('') || '无外部增益'}</div>
 <div class="skill gray"><span>技能</span><span>伤害占比</span><span>场均命中</span><span>会心率</span><span>秒伤</span></div>
 <div class="skillList">${sk.map((s) => `<div class="skill"><span class="row">${skillIcon(p, s.name)}${esc(s.name)}</span><span>${f((s.d / Math.max(o.dmg, 1)) * 100, 2)}%</span><span>${f(s.count / report().rounds, 1)}</span><span>${f((100 * s.crit) / s.count, 1)}%</span><b>${f(s.d / report().rounds / team.sec, 1)}</b></div>`).join('')}</div>`,
    btn('edit-' + slotOf(team, p), ic('Settings2', 15) + '角色配置', 'button') +
      btn('replay-' + id, ic('History', 15) + '战斗回放', 'button primary'),
    690,
  )
}
function verifyView() {
  const r = report()
  if (!r) return
  pop(
    '首场数据核对',
    `<p>${new Set(r.casts.map((c) => c[1])).size} / 25 名成员有成功施放记录。<br>${r.verify.filter((c) => c.match).length} / ${r.verify.length} 名输出成员的逐击伤害与单场总伤害一致。</p><p class="hint">基础种子 ${team.seed}，每人按固定编号独立派生。对照组只关闭外部团辅和阵眼，保留个人属性与循环。</p>
 <div class="checkLine gray"><span>成员</span><span>种子</span><span>逐击加总</span><span>引擎总伤害</span><span>差值</span></div><div class="impactBody">${r.verify.map((v, i) => `<div class="checkLine"><span>${esc(titleOf(lookup(v.id)))}</span><span>${r.requests[i].team.seed}</span><span>${f(v.traced)}</span><span>${f(v.damage)}</span><b class="${v.match ? 'good' : 'bad'}">${f(v.traced - v.damage)}</b></div>`).join('')}</div>`,
    btn('rules', '计算规则', 'text') +
      '<span class="fill"></span>' +
      btn('download', ic('Download', 15) + '导出输入与结果', 'button primary'),
    685,
  )
}
function replayView() {
  const r = report()
  if (!r) return noResults()
  return `<main class="playback"><section class="panel plot"><div class="heading"><h2>首场团队秒伤</h2><span class="fill"></span>${btn('exportLog', ic('Download', 16) + '导出首场记录', 'text')}</div>
 ${graph(r, 1200, 114)}
 <div class="transport row">${ib('play', 'Play', '播放或暂停', 17)}${ib('prev', 'StepBack', '上一条记录')}${ib('next', 'StepForward', '下一条记录')}<input type="range" class="range" id="seek" min="0" max="${team.sec * 16 - 1}" step="1" value="${playTime}"><b id="now"></b><small> / ${time(team.sec)}</small><select id="speed"><option value="1">1×</option><option value="2">2×</option><option value="5">5×</option><option value="10">10×</option></select></div></section>
 <div class="reports lower"><section class="panel"><div class="heading">${tabs('logType', ['技能施放', '增益触发', '伤害事件'], logType)}<div class="fill"></div><select id="focusId">${option('全团成员', 0, focusId)}${team.party.map((p, i) => option(i + 1 + ' · ' + titleOf(p), p.id, focusId)).join('')}</select></div><div class="hitLine gray"><span>时间</span><span>成员</span><span>${logType === 1 ? '生效增益' : '技能'}</span><span>${logType === 2 ? '会心' : '宏行'}</span><span>${['帧号', '时长', '伤害'][logType]}</span></div><div id="hits" class="scroll"></div></section>
 <section class="panel"><div class="heading"><h2>生效中的增益</h2><span class="fill"></span><span id="frame" class="muted"></span></div><div id="buffs" class="scroll"></div></section></div></main>`
}
function replayLog(r) {
  let events =
    logType === 0
      ? (r.castList ??= r.casts.map(([frame, id, line, skill]) => [frame, id, skill, frame, line]))
      : logType === 1
        ? (r.activations ??= r.rows
            .flatMap((v) =>
              v.events.map(([id, k, s, e, mask, line, skill, stacks, source]) => [
                s,
                id,
                (source ? titleOf(lookup(source)) + ' · ' : '') + skill + ' → ' + v.name,
                v.instant ? '回复 ' + stacks : f((e - s) / 16, 2) + ' 秒',
                source ? (v.trigger === 'crit' ? '会心' : '—') : line,
              ]),
            )
            .sort((a, b) => a[0] - b[0]))
        : r.events
  if (focusId) events = events.filter((h) => h[1] === focusId)

  return events
}
function seek(frame) {
  const r = report()
  if (!r || tab !== 2) return
  playTime = Math.max(0, Math.min(team.sec * 16 - 1, Math.floor(frame)))
  const play = playTime / 16
  $('#seek').value = playTime
  $('#now').textContent = fmt(play)
  $('#frame').textContent = '第 ' + playTime + ' 帧'
  $('.cursor').style.left = (100 * play) / team.sec + '%'
  const events = replayLog(r)
  let i = events.findIndex((h) => h[0] >= playTime)
  if (i < 0) i = events.length - 1
  $('#hits').innerHTML =
    events
      .slice(Math.max(0, i - 2), Math.min(events.length, Math.max(40, i + 40)))
      .map(([t, id, n, d, c]) =>
        btn(
          'frame-' + t,
          `<span>${fmt(t / 16)}</span><span class="row">${face(lookup(id), 21)}${esc(titleOf(lookup(id)))}</span><span>${esc(n)}</span><span class="warn">${logType === 2 ? (c ? '会心' : '') : c}</span><b>${logType === 2 ? f(d) : d}</b>`,
          'hitLine ' + (t === playTime ? 'highlight' : ''),
        ),
      )
      .join('') || '<div class="empty">当前成员没有相关记录</div>'
  $('#buffs').innerHTML =
    r.display
      .filter((v) => v.dst.length && rangesFor(v, focusId).some(([a, b]) => a <= playTime && playTime < b))
      .map((r) => {
        let span = rangesFor(r, focusId).find(([a, b]) => a <= playTime && b > playTime)
        return btn(
          'effect-' + r.id,
          `${img(r.pic, 24)}${r.name}<small>${esc(r.source || nameAt(r.src))}</small><span class="fill"></span><span>${'剩余 ' + f((span[1] - playTime) / 16, 1) + ' 秒'}</span>`,
          'listRow',
          r.kindText,
        )
      })
      .join('') || '<div class="empty">当前帧没有生效的增益</div>'
}
function pause() {
  clearInterval(playTimer)
  playTimer = null
  if ($('[data-a="play"]')) $('[data-a="play"]').innerHTML = ic('Play', 17)
}
function play() {
  if (playTimer) return pause()
  if (playTime >= team.sec * 16 - 1) seek(0)
  $('[data-a="play"]').innerHTML = ic('Pause', 17)
  playTimer = setInterval(() => {
    seek(playTime + Number($('#speed').value))
    if (playTime === team.sec * 16 - 1) pause()
  }, 62.5)
}
function linkedDialog() {
  const r = report()
  if (!r) {
    toast('请先运行当前配置')
    return
  }
  const rows = r.links.map(([t, id, l, skill, k]) => {
    const sources = r.rows.filter((v) => v.idx === k && rangesFor(v, id).some(([a, b]) => a <= t && b > t))
    return `<div class="causal"><div class="row">${btn('castLink-' + t, ic('Timer', 14) + fmt(t / 16), 'text accent')}<small>第 ${t} 帧</small><span class="fill"></span>${btn('line-' + slotOf(team, lookup(id)) + ':' + l, ic('SquareCode', 14) + '第 ' + l + ' 行', 'text')}</div>
  <div class="row chain">${sources.map((o) => btn('effect-' + o.id, face(lookup(o.who), 29) + '<span>' + esc(titleOf(lookup(o.who))) + '<small>' + o.name + '</small></span>', 'chainItem')).join('') || rules[k].name}${ic('ArrowRight', 18)}
  ${btn('line-' + slotOf(team, lookup(id)) + ':' + l, face(lookup(id), 29) + '<span>' + esc(titleOf(lookup(id))) + '<small>' + esc(skill) + '</small></span>', 'chainItem')}</div>
  <code>${esc(lookup(id).macro.split('\n')[l - 1] || '')}</code></div>`
  })
  pop(
    '宏联动记录 <em>首场</em>',
    rows.join('') || '<div class="empty">没有命中队友增益条件的施放记录</div>',
    btn('macros', ic('SquareCode', 15) + '团队宏', 'text') +
      '<span class="fill"></span>' +
      btn('close', '关闭', 'button'),
    545,
  )
}
