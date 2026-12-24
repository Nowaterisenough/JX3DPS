let draft,
  editIndex = 0,
  effectKey = '',
  macroTeam,
  debugSteps = [],
  debugToken = 0,
  step = -1,
  bps = [],
  macroI = 0,
  logType = 0
const number = (k, l, v, min, max, u = '', step = 1) =>
  `<label>${l}<span class="field"><input id="${k}" type="number" required min="${min}" max="${max}" value="${v}" step="${step}"><i>${u}</i></span></label>`
const value = (k) => +$('#' + k).value,
  valid = () => $$('input,select', dlg).every((x) => x.reportValidity())
const note = (s) => '<p class="hint">' + s + '</p>'
const nameInput = (l, v) =>
  `<label>${l}<input id="name" maxlength="${l === '成员名称' ? 16 : 24}" placeholder="${l === '成员名称' ? '使用心法名' : '输入名称'}" value="${esc(v)}"></label>`
function replaceDialog(i) {
  editIndex = i
  const c = team.party[i].code
  pop(
    '更换心法 <em>' + groupNames[group(i)] + ' · ' + ((i % 5) + 1) + ' 号位</em>',
    `<div class="find">${ic('Search')}<input id="search" placeholder="搜索心法或门派" autocomplete="off"></div>` +
      ['tank', 'heal', 'dps']
        .map(
          (role) =>
            `<div class="pickGroup"><h3 class="role ${role}">${ic(roleIcon[role], 15)}${roleNames[role]}</h3><div class="choices">${Object.values(
              DB,
            )
              .filter((o) => o.role === role)
              .map((o) =>
                btn(
                  'pick-' + o.code,
                  face(o, 31) +
                    `<span>${o.name}<small>${o.sect}${o.kind ? ' · ' + o.kind : ''}</small></span>` +
                    (c === o.code ? ic('Check', 14) : ''),
                  'choice ' + (c === o.code ? 'sel' : ''),
                ),
              )
              .join('')}</div></div>`,
        )
        .join('') +
      '<div id="none" hidden>无匹配的心法</div>',
    '',
    810,
  )
  $('#search').focus()
}
function leaderDialog(g) {
  const leader = leaderOf(team, g)
  pop(
    groupNames[g] + '阵眼' + (team.shared ? '' : ' · 团队增益已关闭'),
    team.party
      .slice(g * 5, g * 5 + 5)
      .map((p, i) => {
        const info = formations[p.code]
        const desc = forCode(p.code)
          .filter((r) => r.form && p.emit[r.k].enabled)
          .sort((a, b) => a.tier - b.tier)
          .map(
            (r) =>
              '<small><strong>' + formScope(r) + '</strong>　' + r.skill + ' · ' + r.kindText + '</small>',
          )
          .join('')
        return btn(
          'setLeader-' + g + ':' + p.id,
          face(p, 32) +
            '<span class="formationText"><b>' +
            String(g * 5 + i + 1).padStart(2, '0') +
            '　' +
            esc(titleOf(p)) +
            ' · ' +
            info.name +
            '</b><small>' +
            info.note +
            '</small>' +
            desc +
            (info.limit ? '<small>' + info.limit + '</small>' : '') +
            '</span>' +
            (leader === p ? ic('Check', 18) : ''),
          'listRow formationOption' + (leader === p ? ' current' : ''),
        )
      })
      .join(''),
    report() && team.shared ? btn('impact-' + leader.id + ':formation', '复算本队阵法收益', 'button') : '',
    680,
  )
}
function params(k) {
  pop(
    '战斗参数',
    `<div class="fields">${number('level', '首领等级', team.level, 50, 54, '级')}${number('shield', '基础防御', team.shield, 0, 100000)}${number('resist', '额外减伤', team.resist || 0, 0, 100, '%')}${number('dist', '首领距离', team.dist, 0, 100, '尺', 0.01)}${number('sec', '战斗时长', team.sec, 1, 1800, '秒')}${number('count', '模拟场数', team.count, 1, 100000, '场')}${number('seed', '基础种子', team.seed, 0, 4294967295)}</div><label class="block">首领气血阶段<input id="phases" value="${team.phases.map((v) => v.join(' ')).join('，')}" placeholder="例如 120 70，240 30"></label>${note('每组填写开始秒数和剩余气血百分比，留空保持满血。')}
<div class="row fieldLine">首领事件<span class="fill"></span><button type="button" class="text accent" id="addMechanic">添加事件</button></div><div id="mechanics"></div><p id="problem" class="bad"></p>`,
    confirmBtn('setParams'),
    510,
  )
  const add = (f = 0, action = '受击', target = team.party[active].id) => {
    const row = document.createElement('div')
    row.className = 'mechanic'
    row.innerHTML = `<input aria-label="战斗时间（秒）" type="number" value="${f / 16}" min="0" max="1800" step="any"><select>${['受击', '被会心', '闪避', '定身'].map((n) => option(n, n, action)).join('')}</select><select>${team.party.map((p, i) => option(i + 1 + ' · ' + titleOf(p), p.id, target)).join('')}</select><input type="number" aria-label="定身秒数" min="0.0625" step="any" max="1800" value="${action === '定身' ? target / 16 : 5}"><button class="text" aria-label="移除">${ic('X')}</button>`
    const [time, kind, dest, len, del] = row.children
    const update = () => {
      dest.hidden = kind.value === '定身'
      len.hidden = !dest.hidden
      time.title = '发生时间（秒）'
      len.title = '定身时长（秒）'
    }
    del.onclick = () => row.remove()
    kind.onchange = update
    update()
    $('#mechanics').append(row)
  }
  for (const ev of team.mechanics || []) add(...ev)
  $('#addMechanic').onclick = () => add()
  $('#' + k)?.select()
}
function applyParams() {
  if (!valid()) return
  const x = $('#phases').value.trim(),
    arr = x ? x.split(/[,，]/).map((t) => t.trim().split(/\s+/).map(Number)) : []
  try {
    validatePhases(arr, value('sec'))
  } catch (error) {
    $('#problem').textContent = error.message
    return
  }
  const mechanics = $$('.mechanic')
    .map((row) => {
      const [time, kind, dest, len] = row.children
      return [
        Math.round(+time.value * 16),
        kind.value,
        kind.value === '定身' ? Math.round(+len.value * 16) : +dest.value,
      ]
    })
    .sort((a, b) => a[0] - b[0])
  if (
    mechanics.some(
      ([t, k, v]) =>
        t < 0 || t >= value('sec') * 16 || (k === '定身' && (v < 1 || t + v > value('sec') * 16)),
    )
  ) {
    $('#problem').textContent = '事件时间须在战斗时长内'
    return
  }
  change(() => {
    team.mechanics = mechanics
    for (let k of ['level', 'resist', 'shield', 'dist', 'sec', 'count', 'seed']) team[k] = value(k)
    team.phases = arr
  })
}
function allEffects() {
  pop(
    '增益设置',
    `<div class="row fieldLine">团队增益<span class="fill"></span>${switcher('shared', team.shared, '团队增益总开关')}</div>` +
      team.party
        .map((p, i) => {
          const options = forCode(p.code)
          return options.length
            ? `<div class="effectGroup"><span>${face(p, 24)}<b>${i + 1} · ${esc(titleOf(p))}</b></span><div class="tagList">${options.map((r) => btn('effect-' + p.id + ':' + r.k, img(r.pic, 19) + r.name, 'tag ' + (p.emit[r.k].enabled && allows(p, r.k) && (!r.form || leaderOf(team, group(i)) === p) ? '' : 'off'))).join('')}</div>${ib('macro-' + i, 'SquareCode', '编辑宏')}</div>`
            : ''
        })
        .join('') +
      note('开启增益仍需宏施放。点选增益可调整范围、核对触发记录。'),
    btn('rules', '查看未计入项', 'text'),
    660,
  )
}
function scopeOptions(v, r, i) {
  if (r.scope === 'party') {
    const list = team.party.flatMap((a, j) =>
      j !== i && group(j) === group(i) && isD(a) && matchesSchool(r, a)
        ? [[j + 1 + ' · ' + titleOf(a), 'p' + a.id]]
        : [],
    )
    list.unshift([r.radius ? '本队 · ' + r.radius + ' 尺' : '本队', 'party'])
    if (!list.some(([, key]) => key === v))
      list.push([v === 'g' + group(i) ? '本队 · 指定小队' : '指定目标不在本队', v])
    return list.map(([label, key]) => option(label, key, v)).join('')
  }
  return (
    option('全团', 'raid', v) +
    option('施放者所在小队', 'party', v) +
    groupNames.map((n, g) => option(n, 'g' + g, v)).join('') +
    team.party.map((a, i) => (isD(a) ? option(i + 1 + ' · ' + titleOf(a), 'p' + a.id, v) : '')).join('')
  )
}
function effectDialog(id) {
  if (id.startsWith('all:')) {
    const row = tracks().find((r) => r.id === id)
    if (!row) return
    return pop(
      row.name + (report() ? ' · 合并覆盖 ' + f(row.avg * 100, 1) + '%' : ' · 增益来源'),
      note('每人每帧只计一次，点击施放者查看记录。') +
        row.parts
          .map(
            (r) =>
              `<div class="row fieldLine">${btn('effect-' + r.id, face(team.party[r.src], 24) + esc(r.src + 1 + ' · ' + titleOf(team.party[r.src])), 'text')}<span class="fill"></span><small>${report() ? f(r.avg * 100, 1) + '%' : ''}</small>${report() ? btn('impact-' + r.id, '单独复算', 'text accent') : ''}</div>`,
          )
          .join(''),
      report() ? btn('impact-' + id, '移除全部来源复算', 'button primary') : '',
    )
  }
  const [who, k] = id.split(':'),
    p = lookup(+who),
    r = ruleBy(k),
    row = report()?.rows.find((v) => v.id === id),
    set = p.emit[k],
    i = slotOf(team, p)
  editIndex = i
  effectKey = k
  const msg = !team.shared
    ? '团队增益已关闭'
    : !allows(p, k)
      ? r.selfOnlyTalent
        ? r.selfOnlyTalent + ' · 仅本人'
        : '当前奇穴不提供此效果'
      : !set.enabled
        ? '未计入'
        : r.form && leaderOf(team, group(i)) !== p
          ? '该成员未设为小队阵眼'
          : '运行后查看触发记录'
  pop(
    img(r.pic, 27) + r.name + `<em>${esc(titleOf(p))} · ${i + 1} 号位</em>`,
    `<p>${r.kindText}</p>${fitNote(p, k, row)}${r.icd && report() ? note('首场调息拦截 ' + (report().timerBlocks.find((a) => a[0] === p.id && a[1] === r.idx)?.[2] || 0) + ' 次') : ''}<div class="fieldLine row">触发招式 <b>${r.skill}</b><span class="fill"></span><label class="check"><input type="checkbox" id="enabled" ${!allows(p, k) ? 'disabled' : set.enabled ? 'checked' : ''}>计入增益</label></div>
 <div class="fields">${r.form ? '<label>作用范围<div class="field">' + formScope(r) + '</div></label>' : `<label>作用范围<select id="scope" ${allows(p, k) ? '' : 'disabled'}>${scopeOptions(set.scope, r, i)}</select></label>`}${r.stack ? '<label>初始层数<div class="field">' + layerCount(p, k) + ' 层</div></label>' : '<label>持续时间<div class="field">' + (r.instant ? '瞬时' : r.len ? r.len + ' 秒' : '跟随气场') + '</div></label>'}</div>
 ${
   !row
     ? note(msg)
     : `<div class="mini"><span>首场触发<b>${row.events.length}<small> 次</small></b></span><span>平均覆盖率<b>${r.instant ? '瞬时' : f(row.avg * 100, 1) + '%'}</b></span><span>覆盖输出<b>${row.dst.length}<small> 人</small></b></span></div>
 ${r.instant ? '' : coverageList(row, p)}
 <div class="logEvents">${
   row.events
     .map(([who, key, a, b, mask, line, skill, stacks, source, extra, rank, bonus]) => {
       if (k === 'zhonghe')
         return btn(
           'frameLink-' + a,
           `<span>${fmt(a / 16)}　${esc(titleOf(lookup(Math.log2(mask) + 1)))}</span><span class="fill"></span>${rank} 档　${esc(extra || '未消耗')}<b>${f(bonus)}</b>`,
           'listRow',
         )
       const info = source
         ? esc(titleOf(lookup(source))) + (r.trigger === 'crit' ? '会心' : '')
         : line
           ? '第 ' + line + ' 行'
           : ''
       const extraNote =
         r.scope === 'raid6'
           ? '抽中 ' +
             team.party
               .map((m, i) => (extra & (1 << (m.id - 1)) ? i + 1 : null))
               .filter(Boolean)
               .join(' / ') +
             ' · 内功输出 ' +
             team.party.filter((x) => isD(x) && mask & (1 << (x.id - 1))).length +
             ' 人'
           : r.charge
             ? esc(extra || '未消耗')
             : r.k === 'ytcrit'
               ? '攻击 +' + stacks + '%'
               : r.instant
                 ? '回复 +' + stacks
                 : team.party.filter((x) => isD(x) && mask & (1 << (x.id - 1))).length + ' 人'
       return btn(
         'frameLink-' + a,
         `<span>${fmt(a / 16)}${r.instant ? '' : ' – ' + fmt(b / 16)}</span><span class="fill"></span>${esc(skill)}<small>${extraNote}</small><small>${info}</small>${ic('ChevronRight', 14)}`,
         'listRow',
       )
     })
     .join('') || note('未触发，请检查宏、前置状态和作用范围。')
 }</div>`
 }`,
    (r.self || r.trigger === 'crit' || r.trigger === 'hit'
      ? ''
      : btn('line-' + i + ':' + (row?.events?.[0]?.[5] || 0), ic('SquareCode') + '定位宏行', 'text')) +
      (row ? btn('impact-' + id, ic('ChartSpline') + '收益复算', 'text') : '') +
      '<span class="fill"></span>' +
      confirmBtn('applyEffect'),
    r.scope === 'raid6' ? 700 : 590,
  )
}
const bonusFields = {
  attack_percent: '攻击加成',
  overcome_percent: '破防加成',
  crit_basis_points: '会心加成',
  crit_power_percent: '会效加成',
  haste_percent: '加速加成',
  damage_percent: '伤害加成',
  strain_percent: '无双加成',
  pve_percent: '非侠士伤害加成',
  ignore_shield: '无视防御',
}
function bonusEditor(p) {
  const controls = Object.entries(bonusFields).map(([k, n]) =>
    number(
      k,
      n,
      +(((p.stats[k] || 0) * 100) / (k === 'crit_basis_points' ? 10000 : 1024)).toFixed(3),
      0,
      k === 'ignore_shield' ? 100 : 976.562,
      '%',
      0.001,
    ),
  )
  return `<details><summary>主属性与加成</summary><div class="fields stats">${number('majorValue', '已计入的主属性', p.base_major ?? schools[p.code].major, 0, 1000000)}${controls.join('')}</div></details>`
}
function foodEditor(p) {
  const school = schools[p.code]
  const choices =
    school?.permanents ||
    Object.fromEntries(
      Object.entries(definitions.foods[DB[p.code].role]).map(([k, items]) => [k, Object.keys(items)]),
    )
  const current = p.food ? school.raidPermanents : p.permanents || {}
  return `<div class="row sectionName"><h3>常驻增益</h3><span class="fill"></span>${school ? btn('foodDefault', '推荐', 'text') : ''}${btn('foodClear', '清空', 'text')}</div><div class="fields personalFoods">${Object.entries(
    choices,
  )
    .filter(([k]) => k !== '阵法')
    .map(
      ([k, arr]) =>
        `<label>${k}<select data-personal="${k}">${option('无', '', current[k] || '')}${arr.map((v) => option(v.name || v, v.name || v, current[k])).join('')}</select></label>`,
    )
    .join('')}</div>`
}
const chosenFoods = () =>
  Object.fromEntries(
    $$('[data-personal]')
      .filter((b) => b.value)
      .map((b) => [b.dataset.personal, b.value]),
  )
const supportBindings = (c) =>
  new Set(
    [...supportCatalog[c].groups.flatMap((g) => g.choices), ...Object.values(supportCatalog[c].books).flat()]
      .map((x) => x.field)
      .filter(Boolean),
  )
function talentEditor(p, profile) {
  const school = schools[p.code],
    used = new Set()
  const picks = profile.slot_groups.map((g, i) => {
    const entries = profile.groups[g].choices.filter((t) => !school || school.talents.includes(t.name))
    const has = (t) =>
      school
        ? p.tal.includes(t.name)
        : t.effect
          ? true
          : t.action
            ? (p.opt.talentAction ?? 1)
            : t.field && p.opt[t.field] === t.value
    const selected =
      p.talentIds?.length === 9
        ? entries.find((t) => t.id === p.talentIds[i])
        : entries.find((t) => !used.has(t.id) && has(t))
    if (selected) used.add(selected.id)
    return `<label class="talent"><span>${selected ? img(selected.icon, 27, 'face') : '—'}</span><select data-tier="${i}" id="tal${i}">${option('未选择', '', selected?.id)}${entries.map((t) => option(t.name + (!school && !t.modeled ? ' · 仅保存' : ''), t.id, selected?.id)).join('')}</select></label>`
  })
  return '<h3 class="sectionName">奇穴</h3><div class="talents">' + picks.join('') + '</div>'
}
function supportRecipes(p) {
  const left = { ...p.opt }
  const sections = Object.entries(supportCatalog[p.code].books).map(([skill, options]) => {
    const choices = [...options]
      .sort((a, b) => (b.value || 0) - (a.value || 0))
      .map((x) => {
        const on = p.supportBooks ? p.supportBooks.includes(x.id) : x.value && left[x.field] >= x.value
        if (on) left[x.field] -= x.value
        return `<label class="check"><input type="checkbox" data-manual="${x.id}" ${on ? 'checked' : ''}>${esc(x.desc || x.name)}${x.field ? '' : ' · 仅保存'}</label>`
      })
    return (
      '<details><summary>' +
      skill +
      ' · 限选四本</summary><div class="memberBook">' +
      choices.join('') +
      '</div></details>'
    )
  })
  return '<h3 class="sectionName">秘籍</h3>' + (sections.join('') || note('此心法暂无已接入的端游秘籍。'))
}
function applySupportTalents(p, selected) {
  const model = supportCatalog[p.code],
    o = p.opt
  for (const t of model.groups.flatMap((g) => g.choices)) if (t.field) o[t.field] = 0
  if (model.action) o.talentAction = Number(selected.some((t) => t.action))
  for (const t of selected) if (t.field) o[t.field] = t.value
}
function applySupport(p, selected) {
  const o = p.opt
  applySupportTalents(p, selected)
  p.supportBooks = $$('[data-manual]:checked').map((x) => +x.dataset.manual)
  try {
    Object.assign(o, bookValues(p.code, p.supportBooks))
  } catch (error) {
    $('#problem').textContent = error.message
    return false
  }
  return true
}

let memberDraft, initialControls
const formSnapshot = () =>
  JSON.stringify([
    ...$$('input,select', dlg).map((box) => (box.type === 'checkbox' ? box.checked : box.value)),
    !!draft.loadout?.manual,
  ])
function editDialog(i, pending = copy(team)) {
  memberDraft = pending
  editIndex = i
  draft = copy(memberDraft.party[i])
  const p = draft,
    s = schools[p.code],
    sc = DB[p.code]
  const tt = talents[p.code]
  const options = forCode(p.code)
  const abilities = options
    .map(
      (r) =>
        `<div class="row fieldLine">${img(r.pic, 23)}${r.name}<span class="fill"></span><small id="ability_${r.k}">${r.skill === r.name ? (r.len ? r.len + ' 秒' : '气场') : r.skill}</small><label class="check"><input type="checkbox" id="e-${r.k}" ${p.emit[r.k].enabled ? 'checked' : ''}>计入</label></div>`,
    )
    .join('')
  const checks = (title, k, key) =>
    `<details><summary>${title} <small>${p[k].length} 项</small></summary><div class="checkgrid">${s[k].map((v, j) => `<label class="check"><input type="checkbox" data-${key}="${j}" ${p[k].includes(v) ? 'checked' : ''}>${esc(v)}</label>`).join('')}</div></details>`
  const body =
    `<div class="fields">${nameInput('成员名称', p.name)}${number('delay', '输入延迟', p.delay, 0, 160, '帧')}${number('px', '横向位置', p.x, -100, 100, '尺', 0.1)}${number('py', '纵向位置', p.y, -100, 100, '尺', 0.1)}</div>` +
    (s
      ? `<div class="row sectionName"><h3>角色属性</h3><span class="fill"></span>${p.loadout?.manual ? btn('manualStats', '切换为录入面板', 'text') : btn('resetStats', '恢复预设', 'text')}</div><div class="fields stats">${Object.entries(
          attrKeys,
        )
          .map(([k, n]) => number(k, n, p.stats[k], 0, 1000000))
          .join('')}</div>
 ${bonusEditor(p)}${foodEditor(p)}${talentEditor(p, tt)}
 ${checks('装备特效', 'equipment', 'eq')}${checks('秘籍', 'recipes', 'book')}`
      : actorFields(p) + foodEditor(p) + talentEditor(p, supportCatalog[p.code]) + supportRecipes(p)) +
    (abilities ? '<h3 class="sectionName">可提供的增益</h3>' + abilities : '') +
    '<p class="bad" id="problem"></p>'
  pop(
    face(p, 28) + sc.name + ' · ' + (s ? '角色配置' : '辅助技能'),
    body,
    btn('editMacro-' + i, ic('SquareCode') + '循环宏', 'text') +
      '<span class="fill"></span>' +
      confirmBtn('applyEdit'),
    s ? 760 : 650,
  )
  if (!s) for (const box of $$('[data-personal]')) box.addEventListener('change', updateOptions)
  for (const box of $$('[data-tier]'))
    box.addEventListener('change', () => {
      const v = box.value
      const look = s ? tt : supportCatalog[p.code]
      if (s) updateFields()
      else updateOptions()
      const chosen = look.groups.flatMap((g) => g.choices).find((x) => x.id === v)
      box.parentElement.firstElementChild.innerHTML = chosen ? img(chosen.icon, 27, 'face') : '—'
    })
  if (s) updateFields()
  else updateOptions()
  initialControls = formSnapshot()
  if (p.loadout?.manual) {
    for (const key of [...Object.keys(attrKeys), 'majorValue']) $('#' + key).readOnly = true
  }
  if (Object.keys(p.loadout?.items || {}).length) {
    for (const box of $$('[data-eq]')) box.disabled = true
  }
  for (const box of $$('[data-book]'))
    box.addEventListener('change', () => {
      const issue = recipeIssue(
        s,
        $$('[data-book]:checked').map((x) => s.recipes[x.dataset.book]),
      )
      if (issue) box.checked = false
      $('#problem').textContent = issue
    })
}
function readMember() {
  if (formSnapshot() === initialControls) return copy(draft)
  if (!valid()) return
  const p = copy(draft),
    s = schools[p.code]
  p.name = $('#name').value.trim()
  p.delay = value('delay')
  p.x = value('px')
  p.y = value('py')
  p.permanents = chosenFoods()
  const profile = s ? talents[p.code] : supportCatalog[p.code]
  const ids = $$('[data-tier]').map((box) => box.value)
  const selected = ids
    .map((x, i) => profile.groups[profile.slot_groups[i]].choices.find((t) => t.id === x))
    .filter(Boolean)
  if (new Set(ids.filter(Boolean)).size !== selected.length) {
    $('#problem').textContent = '奇穴不能重复选择'
    return
  }
  p.talentIds = ids
  if (!s) {
    if (!applySupport(p, selected)) return
    let error = readOptions(p)
    if (error) {
      $('#problem').textContent = error
      return
    }
  }
  for (const r of forCode(p.code)) {
    const box = $('#e-' + r.k)
    p.emit[r.k].enabled = box.disabled ? box.dataset.preference === '1' : box.checked
  }
  if (s) {
    p.food = false
    p.base_major = value('majorValue')
    for (const k in bonusFields)
      p.stats[k] = Math.round((value(k) * (k === 'crit_basis_points' ? 10000 : 1024)) / 100)
    for (let k in attrKeys) p.stats[k] = value(k)
    p.tal = selected.map((t) => t.name)
    p.equipment = $$('[data-eq]:checked').map((x) => s.equipment[x.dataset.eq])
    p.recipes = $$('[data-book]:checked').map((x) => s.recipes[x.dataset.book])
    const issue = recipeIssue(s, p.recipes)
    if (issue) {
      $('#problem').textContent = issue
      return
    }
    const count = {}
    for (const g of p.equipment) {
      let slot = s.equipmentSlots[g]
      if (slot) {
        count[slot] = (count[slot] || 0) + 1
        if (count[slot] > (slot === '戒指' ? 2 : 1)) {
          $('#problem').textContent = slot + '特效冲突'
          return
        }
      }
    }
  }
  return p
}
function applyEdit() {
  const p = readMember()
  if (!p) return
  memberDraft.party[editIndex] = p
  if (fingerprint(memberDraft) === fingerprint(team)) return dismiss()
  change(() => {
    team = memberDraft
    active = editIndex
  })
}
function plans() {
  pop(
    '团队方案',
    (archiveNotice() ? `<p class="bad">${archiveNotice()}</p>` : '') +
      (archive.raw != null && archiveNotice() ? btn('backupPlans', '导出原始存档', 'listRow') : '') +
      presetNames
        .map((n, i) =>
          btn(
            'preset-' + i,
            ic('UsersRound') +
              n +
              '<span class="fill"></span><small>' +
              [
                '2 坦克 · 4 治疗 · 19 输出',
                '4 坦克 · 5 治疗 · 16 输出',
                '25 输出',
                '补天诀 → 明尊琉璃体 → 太虚剑意',
                '焚影 · 段氏 · 藏剑 · 万灵',
                '四剑纯 · 天罗阵 · 无方阵',
              ][i] +
              '</small>',
            'listRow',
          ),
        )
        .join('') +
      saved
        .map((s, i) =>
          btn(
            'load-' + i,
            ic('Folder') + esc(s.title) + '<span class="fill"></span><small>' + s.sec + ' 秒</small>',
            'listRow',
          ),
        )
        .join(''),
    btn('import', ic('Import') + '导入', 'text') +
      '<span class="fill"></span>' +
      btn('save', '保存当前方案', 'button primary'),
  )
}
function files() {
  pop(
    '方案管理',
    btn('save', ic('Save') + '保存方案', 'listRow') +
      btn('import', ic('FileUp') + '导入方案', 'listRow') +
      btn('export', ic('FileDown') + '导出当前方案', 'listRow') +
      (report() ? btn('download', ic('Download') + '导出输入与结果', 'listRow') : ''),
    '',
    390,
  )
}
function saveDialog() {
  pop(
    '保存方案',
    nameInput('方案名称', team.title) + '<p id="problem" class="bad"></p>',
    confirmBtn('saveNow', '保存'),
    410,
  )
  $('#name').select()
}
function history() {
  pop(
    '运行记录',
    historyList
      .map((v, i) =>
        btn(
          'record-' + i,
          `<small>#${v.id}</small>${esc(v.t.title)}<span class="fill"></span> <small>${v.t.sec} 秒 · ${v.value.rounds} 场</small><b>${f(v.value.team)} DPS</b>${v === result && current() ? ic('Check') : ''}`,
          'listRow',
        ),
      )
      .join('') || '<div class="empty">暂无运行记录</div>',
    note('选择记录可恢复当时的阵容、宏与运行结果。'),
    530,
  )
}
function ruleDialog() {
  pop(
    '计算规则 · 苍生铸世',
    `<div class="docs"><h3>25 份宏，共用一条战斗时间轴</h3><p>每秒 16 帧。同帧动作全部结束后，成功触发的增益从下一帧影响队友。宏可用 <code>[buff:团·仙王蛊鼎]</code> 读取团队效果。成员默认重合。角色配置的横纵位置用于判断友方距离，敌方判定单独使用首领距离。</p>
 <h3>成员与收益</h3><p>23 种输出心法使用仓库规则。4 种坦克、5 种治疗仅模拟已列出的辅助动作，跳过承伤、仇恨、治疗量和个人输出。首领按配置的气血阶段战斗，不按实际伤害扣血。无团辅组用相同种子执行相同宏，关闭外部增益。技能顺序可能随宏条件改变。</p>
 <h3>距离判定</h3><p>主动招式按施放距离检查，范围伤害按命中位置判断。部分招式距离为模型值，尚待实测。</p>
 <h3>增益处理</h3><p>同名增益不叠加，劲风优先于破风。故长、归元仅本人受益。普通气场次帧对本队 10 尺内成员生效，随本人气场同时结束。号令三军每场一次。飘黄每名受益者 50 秒内限一次。每队独立设置一名阵眼。焚影阵按全团随机 6 人抽取，坦克、治疗也占名额。其他效果按本队或阵眼本人处理。受击、被会心、闪避、首领定身依赖手动填写的首领事件。已核对 35 场旗舰端团本日志，未观测到无方五重附伤。该附伤按技能 28947 和历史选档模型估算，未单列毒性破防时使用面板破防。箭穿七札的会心等级转伤按公开计算器估算。重伤和未收录技能未计入。部分内置调息待验证。气场只统计战斗中由宏施放的部分，时间轴显示至少一人获得效果的时间，覆盖率按适用输出成员各自覆盖时长的平均值计算，收益以移除后重算为准。</p>
 <h3>辅助技能</h3><p>坦克按每 96 点基础体质、治疗按每 45 点基础根骨折算一层，最多 100 层。相知可选择商角目标，宫在该目标周围扩散庄周梦。左旋每跳增加 24 秒。蛊鼎与飘黄分别按受益者记录 115 秒和 50 秒间隔。各成员按支持范围配置奇穴、秘籍、加速和位置。</p>
 <h3>仍待实测</h3><p>各心法的技能与资源页列出对应假设。朝圣言、蛊鼎、左旋和落子等部分基础调息沿用技能表或赛季样本值，可用实际记录校正。缺少 50 级内力消耗与回复表、部分公共调息及受击数据，除灵素已核对的百分比内力机制外，未计通用内力枯竭、受击回能、走位、角色死亡、自动选人、弄梅与未收录分支。复算结果仅用于本配置对比。</p>
 <div class="refs"><a href="https://github.com/Nowaterisenough/JX3DPS/blob/d7f24f904dfdd22c40c7303f11429ce4f5d370f6/docs/season50_pve_attribute_audit.md" target="_blank" rel="noreferrer">赛季校准</a><a href="https://data.jx3box.com/talent/std/v20261030.json" target="_blank" rel="noreferrer">奇穴表</a><a href="https://github.com/jx3dps-online/jx3dps-online-public/tree/54d8ccdb7528ba2b305a31f77c5710152d37bd9b/src/数据/团队增益" target="_blank" rel="noreferrer">团队增益</a><a href="https://www.cjdps.com/gear.html?v=1.31.0.20261204.1455" target="_blank" rel="noreferrer">阵眼触发</a><span>图标 · JX3BOX</span></div></div>`,
    btn('close', '关闭', 'button'),
    630,
  )
}
