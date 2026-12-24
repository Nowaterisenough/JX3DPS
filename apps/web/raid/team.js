const memberColor = (p) => (DB[p.code].role === 'tank' ? '#8bb7ff' : isD(p) ? '#d8e0ed' : '#63d8ba')
function teamView() {
  return `<main class="workspace"><div class="maincol">${matrix()}${timeline()}</div><aside>${summary()}${inspect()}</aside></main>`
}
function matrix() {
  const c = (role) => team.party.filter((m) => DB[m.code].role === role).length
  return `<section class="panel roster"><div class="heading"><h2>团队阵容 <em>25 人</em></h2><div class="legend">${['tank', 'heal', 'dps'].map((role) => `<span class="role ${role}">${ic(roleIcon[role], 15)}${roleNames[role]} <b>${c(role)}</b></span>`).join('')}</div><span class="fill"></span>${btn('macros', ic('SquareCode', 15) + '团队宏', 'text')}${btn('exchange', ic('ArrowLeftRight', 14) + (manual ? '取消换位' : '交换位置'), 'text ' + (manual ? 'accent' : ''), '也可拖动成员换位')}${ib('replace-' + active, 'UserRoundPlus', '更换选中心法', 17)}</div><div class="board">
 ${groupNames
   .map((n, g) => {
     const leader = leaderOf(team, g)
     return `<div class="party"><div class="gHead"><b>${n}</b>${btn('leader-' + g, formations[leader.code].label + ic('ChevronDown', 12), team.shared ? 'formation' : 'formation muted', n + '阵眼 · ' + titleOf(leader) + ' · ' + formations[leader.code].name)}</div>
 ${team.party
   .slice(g * 5, g * 5 + 5)
   .map((m, s) => {
     const i = s + 5 * g,
       o = DB[m.code],
       rec = info(m.id),
       label = m.name || o.name
     return `<button class="person ${o.role} ${i === active ? 'selected' : ''} ${manual && i !== active ? 'swap' : ''}" data-a="slot-${i}" draggable="true" data-slot="${i}" aria-label="${n} ${s + 1} 号位 ${esc(label)}">
 <span class="portrait">${face(m, 34)}${leader === m ? '<i>' + ic('Crown', 10) + '</i>' : ''}</span>
 <span class="pDetails"><b>${esc(label)}</b><small>${m.name ? o.name : !isD(m) ? ic(roleIcon[o.role], 12) + roleNames[o.role] : rec ? f(rec.dps) + ' <em>DPS</em>' : o.sect + ' · ' + o.kind}</small></span><span class="pEdit" data-a="replace-${i}" aria-label="更换心法">${ic('ChevronsUpDown', 14)}</span>
 </button>`
   })
   .join('')}</div>`
   })
   .join('')}</div></section>`
}
function summary() {
  const r = report(),
    old = result?.value
  return `<section class="panel summary">
 <div class="summaryTop"><h2>团队秒伤</h2><span class="fill"></span>${r ? btn('verify', ic(r.verify.every((v) => v.match) ? 'CircleCheck' : 'CircleAlert', 14) + (r.rounds === 1 ? '单场' : f(r.rounds) + ' 场 · ' + r.workers + ' 线程 · ' + f(r.elapsed, 2) + ' 秒'), 'text', '首场逐击核对与引擎输入') : `<span class="warn">${old ? '配置已修改' : '等待计算'}</span>`}</div>
 <div class="metric"><b id="dps">${f(r?.team)}</b>${r?.base ? btn('tab-1', ic(r.team >= r.base ? 'ArrowUpRight' : 'ArrowDownRight', 15) + pct(r.team, r.base).replace('+', ''), 'change', '相比无团队增益') : ' '}</div>
 <div class="comp"><span>无团辅 <b>${f(r?.base)}</b></span><span>团辅收益 <b class="good">${plus(r ? r.team - r.base : null)}</b></span></div>
 <div class="chartBox">${graph(r)}</div>
 </section>`
}
function tracks() {
  return report()?.display || displayRows(metricRows(rowsFor(team), team), team)
}
function spanButton(r, j) {
  const m = team.party[r.src],
    color = hues[j % hues.length],
    coverage = r.cover
  const desc =
    r.auto && !current()
      ? '运行后显示触发时间'
      : !r.dst.length
        ? '未产生有效覆盖'
        : r.name + ' · ' + (r.events?.length || 0) + ' 次触发 · ' + r.dst.length + ' 人 · ' + r.kindText
  return btn(
    'effect-' + r.id,
    `<span class="laneName">${img(r.pic, 22)}<b>${r.name}</b></span><span class="origin">${esc(r.source || titleOf(m))}</span><span class="axis" style="--color:${color}">${r.spans.map(([start, end]) => `<i style="left:${(start / 16 / team.sec) * 100}%;width:${((end - start) / 16 / team.sec) * 100}%"></i>`).join('')}</span><span class="cov">${r.auto && !current() ? '待运行' : r.instant ? '瞬时' : !r.dst.length ? '未生效' : f(100 * coverage, 1) + '%'}</span>`,
    'lane ' + (r.dst.length ? '' : 'off'),
    desc,
  )
}
function timeline() {
  const all = tracks(),
    visible = all.filter(
      (v) =>
        !trackFilter ||
        (trackFilter === 1
          ? v.parts?.some((row) => row.who === team.party[active].id) ||
            v.who === team.party[active].id ||
            v.dst.includes(team.party[active].id)
          : v.overlap > 0 || !v.dst.length),
    )
  return `<section class="panel timeline"><div class="heading"><h2>增益时间轴 <em>首场</em></h2>${tabs('track', ['全部', '当前成员', '重叠与失效'], trackFilter)}<span class="fill"></span>${current() ? btn('linked', ic('Workflow', 15) + '宏联动 ' + report().links.length, 'text' + (report().links.length ? ' accent' : '')) : ''}${btn('allEffects', ic('SlidersHorizontal', 14) + '增益设置', 'text')}${switcher('shared', team.shared, '团队增益总开关')}</div>
 <div class="ticks lane"><span>增益</span><span>来源</span><div class="times">${[0, 0.2, 0.4, 0.6, 0.8, 1].map((v) => '<span>' + time(team.sec * v) + '</span>').join('')}</div><span class="cov">覆盖率</span></div>
 <div id="lanes">${visible.map((r, i) => spanButton(r, i)).join('') || '<div class="empty">' + (team.shared ? '无对应增益' : '已关闭团队增益') + '</div>'}</div></section>`
}
function inspect() {
  const p = team.party[active],
    sc = DB[p.code],
    rec = info(p.id),
    out = forCode(p.code).filter((u) => allows(p, u.k))
  const own = current() ? report().rows.filter((v) => v.who === p.id) : [],
    incoming = tracks().filter((v) => v.dst.includes(p.id) && v.spans.length)
  const count = new Set(own.filter((r) => r.spans.length).flatMap((r) => r.dst)).size
  return `<section class="panel inspect"><div class="scene">${$('#art').innerHTML}<div class="sceneFade"></div>
 <div class="personTitle">${face(p, 45)}<div>${btn('replace-' + active, esc(titleOf(p)) + ic('ChevronDown', 15), 'who')}<p>${sc.sect} <i>·</i> ${p.name ? sc.name : roleNames[sc.role]} <i>·</i> ${groupNames[group(active)]}</p></div></div></div>
 <div class="local">${
   isD(p)
     ? `<div class="mini"><span>个人秒伤<b>${f(rec?.dps, 1)}</b></span><span>团辅收益<b class="good">${plus(rec ? rec.dps - rec.base : null, 1)}</b></span></div>
 <div class="row titleLine"><h3>获得增益</h3><span class="fill"></span>${btn('target-' + p.id, new Set(incoming.map((a) => a.k)).size + ' 项' + ic('ChevronRight', 14), 'text')}</div>
 <div class="incoming">${
   incoming
     .filter((r, i) => incoming.findIndex((a) => a.k === r.k) === i)
     .map((r) =>
       btn('effect-' + r.id, img(r.pic, 26), '', r.name + ' · ' + (r.source || titleOf(team.party[r.src]))),
     )
     .join('') || '<small>暂无增益</small>'
 }</div>`
     : `<div class="mini"><span>提供增益<b>${current() ? own.filter((v) => v.spans.length).length : '—'}<small> 项</small></b></span><span>覆盖输出<b>${current() ? count : '—'}<small> 人</small></b></span></div>
 <div class="row titleLine">${btn('audit-' + active, ic('ChartSpline', 16) + '技能与资源', 'text accent')}<span class="fill"></span>${btn('source-' + p.id, '收益复算' + ic('ChevronRight', 14), 'text')}</div>
 <div class="emissions">${out
   .map((u) => {
     const b = p.emit[u.k]
     return `<div class="row emit">${btn('effect-' + p.id + ':' + u.k, img(u.pic, 28) + `<span>${u.name}<small>${(u.stack ? layerCount(p, u.k) + ' 层 · ' : u.skill === u.name ? '' : u.skill + ' · ') + (current() ? (own.find((v) => v.k === u.k)?.events.length || 0) + ' 次生效' : '待运行')}</small></span>`)}<span class="fill"></span>${switcher('enable-' + p.id + ':' + u.k, b.enabled, u.name)}</div>`
   })
   .join(
     '',
   )}</div>${own.length === 1 && own[0].events?.length && own[0].events.length <= 5 ? '<div class="useTimes">' + own[0].events.map((o) => btn('frameLink-' + o[2], time((o[2] - 1) / 16), 'timeTag', o[6] + (o[8] ? ' · 会心' : ' · 第 ' + o[5] + ' 行'))).join('') + '</div>' : ''}`
 }</div>
 <div class="inspectBtns">${btn('edit-' + active, ic(isD(p) ? 'Settings2' : 'SlidersHorizontal', 16) + (isD(p) ? '角色配置' : '心法配置'), 'button')}${btn('macro-' + active, ic('SquareCode', 16) + '循环宏', 'button')}</div></section>`
}
