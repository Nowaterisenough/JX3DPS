const tentative = {
  tl: '号令三军对 30 尺内队友生效。选用破阵乐后沿用原宏指令，按实际引导时间提供破阵势。',
  mz: '朝圣言的基础调息采用技能表值，实际就绪时间按每次减调息更新。未计未收录招式及持续伤害的减调息。',
  tg: '盾挡要求与实际扣怒量分开处理。扣怒数值待核，默认仅检查 10 怒门槛。未计受击回复。',
  xs: '七宝允许在首领气血低于 30% 时施展拿云式。本人受击或被会心时有 35% 几率越过气血限制。',
  bt: '技能表为 1.5 秒运功、120 秒调息。运功时长待当季实测，受益间隔独立计算。',
  ys: '左旋调息按技能表 40 秒，尚缺当季实测。未计二段提前收招。',
  lj: '落子无悔的 70 秒来自技能表，尚缺当前版本冷却实测。未模拟随机治疗溅射。',
  xz: '只模拟一个选定治疗目标及以该目标为中心的扩散，未计多个单体目标轮换。',
  ls: '未选飘黄时按同队 10 尺判定隐匿，破隐附伤按技能说明估算。选飘黄后改为 15 尺团队增益。',
}
const supportStats = {
  tl: ['战意'],
  mz: ['日灵', '月魂'],
  tg: ['怒气', '格挡值', '肃驾余量'],
  xs: ['禅那'],
  ys: ['剑舞点'],
  lj: ['墨意'],
  ls: ['温寒', '内力‰'],
}
const basicStats = (p) => (DB[p.code].role === 'tank' ? ['基础体质', 96] : ['基础根骨', 45])
function actorFields(p) {
  const [label, rate] = basicStats(p),
    v = p.opt
  const inputs = [],
    checks = []
  for (const [k, fld] of Object.entries(fieldsBy[p.code])) {
    if (supportBindings(p.code).has(k)) continue
    if (fld.bool)
      checks.push(
        `<label class="check"><input type="checkbox" id="opt_${k}" ${v[k] ? 'checked' : ''}>${fld.label}</label>`,
      )
    else if (fld.choices)
      inputs.push(
        `<label>${fld.label}<select id="opt_${k}">${fld.choices.map((n, i) => option(n, fld.values?.[i] ?? i, v[k])).join('')}</select></label>`,
      )
    else inputs.push(number('opt_' + k, fld.label, v[k], fld.min, fld.max, fld.unit))
  }
  const cloud = p.code === 'ys'
  const targetSelect = ['lj', 'xz', 'ys'].includes(p.code)
    ? `<label>${cloud ? '上元目标' : '治疗目标'}<select id="opt_target">${option(cloud ? '自身' : '首位输出', 0, v.target)}${team.party.map((m, i) => ((cloud ? m.id !== p.id : isD(m)) ? option(i + 1 + ' · ' + titleOf(m), m.id, v.target) : '')).join('')}</select></label>`
    : ''
  return `<div class="row sectionName"><h3>心法机制</h3><span class="fill"></span>${btn('supportReset', ic('RotateCcw', 14) + '恢复默认', 'text')}</div>
 <div class="fields optionsGrid">${number('opt_primary', label, v.primary, 0, 100000)}${number('opt_haste', '加速等级', v.haste, 0, 100000)}
 <div class="tier"><span>增益层数</span><div><strong id="tierNumber">${Math.min(100, Math.floor(v.primary / rate))}</strong> / 100</div><small>每 ${rate} 点增加 1 层</small></div>
 ${targetSelect}${inputs.join('')}</div><div class="picks">${checks.join('')}</div>
 <div class="guide">${supportHelp[p.code]}<p>${tentative[p.code]}</p></div>`
}
function readOptions(p) {
  const opt = p.opt
  for (const k in opt) {
    let input = $('#opt_' + k)
    if (!input) continue
    opt[k] = input.type === 'checkbox' ? Number(input.checked) : +input.value
  }
  if (p.code === 'tg' && opt.block > (opt.fort ? 200 : 100)) return '未选坚韧时初始格挡值不能超过 100'
  return ''
}
function readSaved(p, m) {
  const coords = [p.x ?? 0, p.y ?? 0]
  if (!coords.every((v) => Number.isFinite(v) && Math.abs(v) <= 100)) throw Error('位置超出范围')
  ;[m.x, m.y] = coords
  if (isD(m)) return
  if (!p.opt) {
    if (m.code === 'tg') m.opt.block = p.block
    return
  }
  const schema = {
    ...fieldsBy[m.code],
    target: num('', 0, 0, 25),
    primary: num('', 0, 0, 100000),
    haste: num('', 0, 0, 100000),
  }
  for (const [k, fld] of Object.entries(schema)) {
    const v = p.opt[k] ?? fld.initial
    if (!Number.isInteger(v) || v < fld.min || v > fld.max || (fld.values && !fld.values.includes(v)))
      throw Error('无效的技能配置')
    m.opt[k] = v
  }
}
function updateEffectToggle(box, available) {
  if (!available && !box.disabled) {
    box.dataset.preference = box.checked ? '1' : '0'
    box.checked = false
  } else if (available && box.disabled) {
    box.checked = box.dataset.preference === '1'
  }
  box.disabled = !available
}
function updateFields() {
  const ids = new Set($$('[data-tier]').map((box) => box.value))
  for (const r of forCode(draft.code)) {
    if (r.requiredTalent) {
      const enabled = talents[draft.code].groups.some((g) =>
        g.choices.some((t) => t.name === r.requiredTalent && ids.has(t.id)),
      )
      updateEffectToggle($('#e-' + r.k), enabled)
      $('#ability_' + r.k).textContent = enabled ? '本队 · 6 秒' : '未选' + r.requiredTalent
      continue
    }
    if (!r.selfOnlyTalent) continue
    const self = talents[draft.code].groups.some((group) =>
      group.choices.some((t) => t.name === r.selfOnlyTalent && ids.has(t.id)),
    )
    updateEffectToggle($('#e-' + r.k), !self)
    $('#ability_' + r.k).textContent = self ? r.selfOnlyTalent + ' · 仅本人' : '本队 · ' + r.radius + ' 尺'
  }
}
function updateOptions() {
  if (!draft || !$('#tierNumber')) return
  const rate = basicStats(draft)[1],
    stat =
      effectiveOptions({ ...draft, permanents: chosenFoods() }).primary +
      (value('opt_primary') - draft.opt.primary)
  $('#tierNumber').textContent = Math.max(0, Math.min(100, Math.floor(stat / rate)))
  const preview = copy(draft)
  preview.talentIds = $$('[data-tier]').map((box) => box.value)
  readOptions(preview)
  for (const r of forCode(preview.code)) {
    const el = $('#ability_' + r.k)
    const box = $('#e-' + r.k)
    if (box && (r.talentId || r.actionTalentId)) updateEffectToggle(box, allows(preview, r.k))
    if (el)
      el.textContent = !allows(preview, r.k)
        ? '奇穴未激活'
        : r.stack
          ? layerCount(preview, r.k) + ' 层'
          : r.skill === r.name
            ? r.len
              ? r.len + ' 秒'
              : '跟随气场'
            : r.skill
  }
}
function fitNote(p, k, row) {
  const [stat, rate] = basicStats(p)
  const badges = []
  if (layerDiv[k]) badges.push(`<b>${stat} ${f(p.opt.primary)}</b>每 ${rate} 点 1 层`)
  if (radius[k]) badges.push(`<b>${radius[k]} 尺</b>${k === 'meng' ? '以治疗目标为中心' : '以施放者为中心'}`)
  if (row?.locked?.length) badges.push(`<span class="warn">${row.locked.length} 次受益间隔拦截</span>`)
  return badges.length
    ? '<div class="metaBadges">' + badges.map((x) => '<span>' + x + '</span>').join('') + '</div>'
    : ''
}
const tickLabel = (t) => (t == null ? '—' : +(t / 16).toFixed(4) + ' 秒')
const timerLabel = (t) => (t <= 1 ? '无' : t >= 28800 ? '每场一次' : tickLabel(t))
let auditSlot = 1,
  auditFrame = 64,
  auditSkill = ''
function stateAt(rec, t) {
  let state = { values: [...rec.initial], until: {}, aura: {}, charges: {}, gcd: 0, channel: null }
  for (let [at, k, x, y, z] of rec.log) {
    if (at > t) break
    if (k === 'resource') state.values = [x, y, z]
    if (k === 'cd') state.until[x] = y
    if (k === 'charge') state.charges[x] = y
    if (k === 'aura') state.aura[x] = y
    if (k === 'gcd' && !x) state.gcd = y
    if (k === 'prepare') state.channel = y > t ? [x, y] : null
  }
  return state
}
function meterChart(rec) {
  const count = Math.min(2, rec.names.length),
    total = team.sec * 16
  const grid =
    '<path d="M0 2H1000M0 50H1000M0 98H1000" stroke="#303d48" stroke-dasharray="4 6" fill="none" vector-effect="non-scaling-stroke"/>'
  let svg = ''
  if (count)
    for (let j = 0; j < count; j++) {
      const bottom = rec.names[j] === '温寒' ? -5 : 0
      const y = (v) => 98 - (96 * (v - bottom)) / (rec.caps[j] - bottom)
      const line =
        'M0 ' +
        y(rec.initial[j]) +
        rec.log
          .filter((e) => e[1] === 'resource')
          .map((e) => 'H' + (e[0] * 1000) / total + 'V' + y(e[2 + j]))
          .join('') +
        'H1000'
      svg += `<path d="${line}" fill="none" stroke="${hues[j]}" vector-effect="non-scaling-stroke" stroke-width="1.8" stroke-linejoin="round"/>`
    }
  else {
    const groups = report().rows.filter((r) => r.who === team.party[auditSlot].id)
    const barH = 84 / Math.max(1, groups.length)
    svg = groups
      .map((r, j) =>
        r.spans
          .map(
            ([a, b]) =>
              `<rect x="${(a * 1000) / total}" y="${8 + j * barH}" width="${((b - a) * 1000) / total}" height="${barH * 0.7}" rx="3" fill="${hues[j]}" opacity=".76"/>`,
          )
          .join(''),
      )
      .join('')
  }
  return `<div class="auditPlot"><svg viewBox="0 0 1000 100" preserveAspectRatio="none">${grid}${svg}</svg><i id="needle"></i><input aria-label="战斗帧" id="scrub" type="range" min="0" max="${total - 1}" value="${auditFrame}" step="1"></div><div class="ticks">${[0, 0.2, 0.4, 0.6, 0.8, 1].map((q) => '<span>' + time(q * team.sec) + '</span>').join('')}</div>`
}
function auditView() {
  if (!report()) return noResults()
  const members = team.party.map((m, i) => [m, i]).filter(([m]) => !isD(m))
  if (!members.length)
    return `<main class="screen"><section class="panel empty">当前阵容没有坦克或治疗${btn('tab-0', '返回编队', 'button')}</section></main>`
  if (!members.some(([, i]) => i === auditSlot)) auditSlot = members[0][1]
  const p = team.party[auditSlot],
    rec = report().support[p.id]
  auditFrame = Math.min(team.sec * fps - 1, auditFrame)
  const events = rec.log.filter((o) => o[1] === 'cast')
  const rows = report().rows.filter((v) => v.who === p.id)
  return `<main class="audit">
 <section class="panel aList"><div class="heading"><h2>坦克与治疗 <em>${members.length} 人</em></h2></div>
 <div class="scroll">${members.map(([m, i]) => btn('audit-' + i, face(m, 32) + `<span>${esc(titleOf(m))}<small>${groupNames[group(i)]} · ${roleNames[DB[m.code].role]}</small></span>`, 'listRow ' + (i === auditSlot ? 'sel' : ''))).join('')}</div>
 ${btn('tab-0', ic('LayoutGrid', 14) + '团队编排', 'button')}</section>
 <section class="panel aChart"><div class="row"><h2>${esc(titleOf(p))} <em>${rec.names.length ? '资源变化' : '增益覆盖'} · 首场</em></h2><span class="fill"></span>${btn('edit-' + auditSlot, ic('Settings2', 15) + '角色配置', 'text')}${btn('macro-' + auditSlot, ic('SquareCode', 15) + '循环宏', 'text')}</div>
 <div class="row resourceRead"><span id="balances"></span><small id="ownAuras"></small><span class="fill"></span>${ib('auditPrev', 'StepBack', '上次施放')}<b id="aTime"></b>${ib('auditNext', 'StepForward', '下次施放')}</div>
 ${meterChart(rec)}</section>
 <section class="panel aSpells"><div class="heading"><h2>技能调息</h2><span class="fill"></span><small id="gcd"></small></div><div class="aRow gray"><span>技能</span><span>配置调息</span><span>施放</span><span>剩余调息</span></div><div class="scroll" id="aSkills"></div>
 <div class="note">${tentative[p.code]}</div></section>
 <section class="panel aLog"><div class="heading"><h2>施放记录 <em>${events.length} 次</em></h2><span class="fill"></span>${btn('auditAll', '全部技能', 'text')}</div>
 <div class="aEvent gray"><span>时间</span><span>招式</span><span>宏行</span><span>施放时资源</span></div>
 <div id="aEvents" class="scroll"></div></section>
 <section class="panel aStatus"><div class="heading"><h2>团队增益</h2><span class="fill"></span>${btn('source-' + p.id, ic('ChartSpline', 15) + '收益复算', 'text')}</div><div id="aCovered" class="scroll"></div>
 <div class="note">${supportHelp[p.code]}</div></section>
 </main>`
}
function updateAudit(t, select = true) {
  const r = report(),
    p = team.party[auditSlot]
  if (tab !== 3 || !r || !p || !$('#scrub')) return
  const rec = r.support[p.id]
  const end = team.sec * 16
  auditFrame = Math.max(0, Math.min(end - 1, Math.round(t)))
  t = auditFrame
  const state = stateAt(rec, t),
    casts = rec.log.filter((e) => e[1] === 'cast')
  $('#scrub').value = t
  $('#needle').style.left = (t / end) * 100 + '%'
  $('#aTime').textContent = fmt(t / 16) + '　' + t + ' 帧'
  const short = rec.names.slice(0, 2),
    val = (v, j) => (short[j] === '内力' ? +(v / 10).toFixed(1) + '%' : v)
  const all = r.rows.filter((v) => v.who === p.id)
  const facts = [
    '骑御',
    '驰骋',
    '擎刀',
    '盾墙',
    '剑舞',
    '商',
    '角',
    '黑子',
    '白子',
    '七情',
    '千枝绽蕊',
    '千枝伏藏',
    '普渡四方',
  ]
  const activeFacts = facts
    .filter((n) => state.aura[n] > 0)
    .map((n) => n + (state.aura[n] > 1 ? ' × ' + state.aura[n] : ''))
  if (p.code === 'tg' && !state.aura['擎刀']) activeFacts.unshift('擎盾')
  if (p.code === 'tg' && p.opt.sujia) activeFacts.push('肃驾 ' + state.values[2] + '/11')
  if (
    !state.aura['骑御'] &&
    p.code === 'tl' &&
    p.opt.riding &&
    !rec.log.some((o) => o[0] <= t && o[1] === 'aura' && o[2] === '骑御')
  )
    activeFacts.push('骑御')
  $('#ownAuras').textContent = activeFacts.join('　')
  $('#balances').innerHTML = short.length
    ? short
        .map(
          (n, j) =>
            `<span style="--col:${hues[j]}">${n} <b>${val(state.values[j], j)}</b> / ${val(rec.caps[j], j)}</span>`,
        )
        .join('')
    : all
        .map((v, j) => `<span style="--col:${hues[j]}">${v.name} <b>${f(v.cover * 100, 1)}%</b></span>`)
        .join('')
  $('#gcd').textContent = state.channel
    ? state.channel[0] + ' · ' + tickLabel(state.channel[1] - t)
    : '公共调息 ' + tickLabel(Math.max(0, state.gcd - t))
  $('#aSkills').innerHTML = rec.skills
    .map(([n, cd, g, prep, q, num, sp, finish], i) => {
      const left = Math.max(0, (state.until[n] || 0) - t)
      const ct = casts.filter((e) => e[2] === n).length
      const busy = state.channel?.[0] === n
      const title =
        (finish ? '完成后起算 · ' : '') +
        (num > 1 ? '引导 ' + num + ' 跳' : prep ? '运功 ' + tickLabel(prep) : '瞬发') +
        ' · 公共调息 ' +
        tickLabel(g)
      return btn(
        'filterSkill-' + i,
        `<span>${n}</span><span>${timerLabel(cd)}</span><span>${ct}</span><b class="${left || busy ? '' : 'good'}">${busy ? (num > 1 ? '引导中' : '运功中') : left ? (cd === 28800 ? '已使用' : f(left / 16, 2) + ' 秒') : q > 1 ? (state.charges[n] ?? q) + ' / ' + q : '已就绪'}</b>`,
        'aRow ' + (auditSkill === n ? 'sel' : ''),
        title,
      )
    })
    .join('')
  const shown = casts.filter((e) => !auditSkill || auditSkill === e[2])
  const pos = shown.findLastIndex((o) => o[0] <= t)
  const host = $('#aEvents')
  if (select || !host.childElementCount) {
    host.innerHTML =
      shown
        .map(([at, , spell, line, ...res], i) =>
          btn(
            'at-' + at,
            `<span>${fmt(at / 16)}</span><span>${spell}</span><small>${line}</small><span>${short.length ? short.map((n, j) => '<b style="color:' + hues[j] + '">' + val(res[j], j) + '</b>').join(' / ') : '—'}</span>`,
            'aEvent',
            short.map((n, j) => n + ' ' + val(res[j], j)).join(' · '),
          ),
        )
        .join('') || '<div class="empty">未成功施放</div>'
  }
  const old = $('.atEvent', host),
    next = host.children[pos]
  if (old !== next) {
    old?.classList.remove('atEvent')
    next?.classList.add('atEvent')
    if (next) host.scrollTop = next.offsetTop - host.offsetTop - host.clientHeight / 3
  }
  $('#aCovered').innerHTML =
    all
      .map((v) => {
        const targets = team.party.filter(
          (m) => isD(m) && rangesFor(v, m.id).some(([a, b]) => a <= t && b > t),
        )
        const n = v.stack ? layerCount(p, v.k) : 0
        const row = v.events.findLast((e) => e[2] <= t && e[3] > t)
        let layers = v.k === 'gu' && row && t - row[2] >= 480 ? Math.floor(n / 2) : n
        return btn(
          'effect-' + v.id,
          `<span class="row">${img(v.pic, 24)}${v.name}<span class="fill"></span><b class="${targets.length ? 'good' : ''}">${targets.length ? (n ? layers + ' 层 · ' : '') + targets.length + ' 人' : '未覆盖'}</b></span>
  <span class="aTrack">${v.spans.map(([a, b]) => '<i style="left:' + (100 * a) / end + '%;width:' + (100 * (b - a)) / end + '%"></i>').join('')}<em style="left:${(100 * t) / end}%"></em></span>
  <small>${v.events.length} 次触发 · 平均覆盖 ${f(v.cover * 100, 1)}%${v.locked?.length ? ' · ' + v.locked.length + ' 次拦截' : ''}</small>`,
          'aBuff',
          targets.map(titleOf).join('、') || '查看触发条件',
        )
      })
      .join('') || '<div class="empty">无已启用的增益</div>'
}
function coverageList(v, p) {
  const from = v.k === 'meng' ? targetFor(team, p) : p
  const lines = team.party
    .filter((m) => isD(m) && (!v.form || v.candidates.includes(m.id)))
    .map((m) => {
      const id = m.id,
        bits = 1 << (id - 1),
        range = radius[v.k],
        d = yards(from || p, m)
      const seconds = spanSize(rangesFor(v, id)) / 16
      const locked = v.locked.filter((row) => row[3] & bits).length
      let reason = seconds ? f((100 * seconds) / team.sec, 1) + '%' : '未触发'
      if (!seconds) {
        if (!matchesSchool(v, m)) reason = '不适用'
        else if (range && d > range) reason = '超出范围'
        else if (locked) reason = '受益间隔'
        else if (!(bits & v.mask)) reason = '范围外'
        else if (v.nativePriority && v.events.some((e) => e[4] & bits))
          reason = v.k === 'feng' ? '减防已覆盖' : '自身效果优先'
        else if (!v.stacks) reason = '层数为零'
        else if (v.events.length) reason = '未选中'
      }
      return btn(
        'target-' + id,
        `<span>${face(m, 20)}${esc(titleOf(m))} <small>${groupNames[group(team.party.indexOf(m))]}</small></span><span>${range ? f(d, 1) + ' 尺' : '—'}</span><span>${f(seconds, 1)} 秒</span><b class="${seconds ? 'good' : 'warn'}">${reason}</b>`,
        'recipient',
      )
    })
    .join('')
  return `<details class="recipientDetails"><summary>逐人覆盖 <small>${v.dst.length} / ${v.form ? v.candidates.length : team.party.filter(isD).length} 人</small></summary><div class="recipient gray"><span>输出成员</span><span>相距</span><span>生效时间</span><span>覆盖率</span></div><div class="recipientList">${lines}</div></details>`
}
