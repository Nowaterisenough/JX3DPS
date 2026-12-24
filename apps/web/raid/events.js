function normalize(data) {
  const x = data?.team || data
  const ok = (n, min, max) => Number.isInteger(n) && min <= n && n <= max
  const require = (v) => {
    if (!v) throw Error('请使用本工作台导出的有效团队方案')
  }
  require(
    x &&
      Array.isArray(x.party) &&
      x.party.length === 25 &&
      Array.isArray(x.leaders) &&
      x.leaders.length === 5 &&
      typeof x.title === 'string' &&
      typeof x.shared === 'boolean',
  )
  require(
    ok(x.sec, 1, 1800) &&
      ok(x.count, 1, 100000) &&
      ok(x.level, 50, 54) &&
      ok(x.shield, 0, 100000) &&
      ok(x.seed, 0, 4294967295) &&
      Number.isFinite(x.dist) &&
      x.dist >= 0 &&
      x.dist <= 100,
  )
  validatePhases(x.phases, x.sec)
  const t = {
    ...makeTeam(),
    title: x.title,
    phases: x.phases.map(([a, b]) => [a, b]),
    leaders: x.leaders.slice(),
    shared: x.shared,
  }
  for (const k of ['sec', 'count', 'level', 'dist', 'shield', 'seed']) t[k] = x[k]
  t.resist = x.resist ?? 0
  t.mechanics = x.mechanics ?? []
  require(
    ok(t.resist, 0, 100) &&
      Array.isArray(t.mechanics) &&
      t.mechanics.length <= 4096 &&
      t.mechanics.every(
        (e) =>
          Array.isArray(e) &&
          e.length === 3 &&
          ok(e[0], 0, t.sec * 16 - 1) &&
          (e[1] === '定身'
            ? ok(e[2], 1, t.sec * 16 - e[0])
            : ['受击', '被会心', '闪避'].includes(e[1]) && ok(e[2], 1, 25)),
      ),
  )
  const ids = new Set()
  t.party = x.party.map((p, index) => {
    require(typeof p.code === 'string' && Object.hasOwn(DB, p.code) && ok(p.id, 1, 25) && !ids.has(p.id))
    ids.add(p.id)
    const m = player(p.code, p.id),
      s = schools[p.code]
    require(
      typeof p.name === 'string' &&
        p.name.length <= 16 &&
        ok(p.block, 0, 100) &&
        ok(p.delay, 0, 160) &&
        typeof p.macro === 'string' &&
        p.macro.length <= 12000,
    )
    for (let k of ['name', 'macro', 'delay', 'block']) m[k] = p[k]
    for (let k in m.emit) {
      const v = p.emit[k] ?? (ruleBy(k).inherits ? p.emit[ruleBy(k).inherits] : undefined)
      if (!v && (!p.opt || ruleBy(k).form || ruleBy(k).requiredTalent)) continue
      require(
        typeof v.enabled === 'boolean' &&
          ok(v.stacks, 1, 100) &&
          typeof v.scope === 'string' &&
          /^(raid|party|raid6|self|g[0-4]|p([1-9]|1\d|2[0-5]))$/.test(v.scope),
      )
      const scope = ruleBy(k).scope === 'party' && v.scope === 'raid' ? 'party' : v.scope
      m.emit[k] = { enabled: v.enabled, scope, stacks: v.stacks }
    }
    readSaved(p, m)
    for (const k of ['talentIds', 'loadout', 'permanents', 'supportBooks'])
      if (p[k] != null) m[k] = copy(p[k])
    if (!s) {
      if (m.talentIds != null && !(Array.isArray(m.talentIds) && m.talentIds.length === 0)) {
        const profile = supportCatalog[m.code]
        const ids = m.talentIds
        require(Array.isArray(ids) && ids.length === profile.slot_groups.length)
        const chosen = ids.filter((id) => id !== '')
        require(
          new Set(chosen).size === chosen.length &&
            ids.every(
              (id, i) => id === '' || profile.groups[profile.slot_groups[i]].choices.some((t) => t.id === id),
            ),
        )
      }
      for (const [k, max] of [
        ['talentAction', 1],
        ['needleBooks', 2],
        ['silkBooks', 1],
        ['longBooks', 2],
        ['shortBooks', 2],
        ['slamBooks', 2],
        ['harmonyBooks', 3],
      ])
        if (p.opt?.[k] != null) {
          require(ok(p.opt[k], 0, max))
          m.opt[k] = p.opt[k]
        }
      if (m.talentIds?.length) {
        const choices = supportCatalog[m.code].groups.flatMap((g) => g.choices)
        applySupportTalents(
          m,
          choices.filter((t) => m.talentIds.includes(t.id)),
        )
      }
      if (!m.opt.fort && m.opt.block > 100) throw Error('格挡值超出上限')
      if (m.supportBooks != null) {
        const derived = bookValues(m.code, m.supportBooks)
        for (const [field, value] of Object.entries(derived)) {
          if (p.opt?.[field] != null && p.opt[field] !== value)
            throw Error(`${index + 1} 号位的秘籍与技能参数不一致`)
        }
        Object.assign(m.opt, derived)
      }
      effectiveOptions(m)
    }
    if (s) {
      for (const k of Object.keys(m.stats)) {
        if (!(k in p.stats)) continue
        require(ok(p.stats[k], 0, 1e6))
        m.stats[k] = p.stats[k]
      }
      for (const [k, opts] of [
        ['tal', s.talents],
        ['recipes', s.recipes],
        ['equipment', s.equipment],
      ]) {
        require(
          Array.isArray(p[k]) && p[k].every((v) => opts.includes(v)) && new Set(p[k]).size === p[k].length,
        )
        m[k] = p[k].slice()
      }
      if (m.talentIds != null && !(Array.isArray(m.talentIds) && !m.talentIds.length)) {
        const profile = talents[m.code]
        require(Array.isArray(m.talentIds) && m.talentIds.length === profile.slot_groups.length)
        m.tal = m.talentIds.flatMap((id, i) => {
          if (id === '') return []
          const choice = profile.groups[profile.slot_groups[i]].choices.find((t) => t.id === id)
          require(choice && s.talents.includes(choice.name))
          return [choice.name]
        })
        require(new Set(m.tal).size === m.tal.length)
        const dependencies = {
          抟空: '梦悠', 风驰: '梦悠', 日月耀临: '日月同辉', 双曜转辉: '日月同辉',
          日月齐光: '日月同辉', 明焰续夜: '日月同辉', 崇光斩恶: '日月同辉',
          箭穿七札: '百里追魂', 辟易: '横断山河', 登锋: '崩血', 迸甲: '阵云结晦',
          朔荒: '阵云结晦', 知微: '踏斗', 连极阵: '踏斗', 涣衍: '裂海横天',
          洄涛: '裂海横天', 滔天: '裂海横天', 连珠: '聚势摧霆', 众嗔: '业因',
          一彻: '玄门', 风逝: '玄门', 夜征: '龙驭', 同尘: '浮生'
        }
        for (const name of m.tal) if (dependencies[name] && !m.tal.includes(dependencies[name]))
          throw Error(`${index + 1} 号位 · 奇穴依赖缺失 · ${name} 需要 ${dependencies[name]}`)
      } else {
        const profile = talents[m.code]
        const free = profile.slot_groups.slice()
        for (const name of m.tal) {
          const slot = free.findIndex((g) => profile.groups[g].choices.some((v) => v.name === name))
          if (slot < 0) throw Error(String(index + 1) + ' 号位 · 奇穴冲突或无效 · ' + name)
          free.splice(slot, 1)
        }
      }
      require(m.tal.length <= 9)
      const issue = recipeIssue(s, m.recipes)
      if (issue) throw Error(`${index + 1} 号位 · ${issue}`)
      for (const key of ['base_major', 'precombat', 'gear_score', 'initial_qidian', 'permanents']) {
        if (p[key] != null) m[key] = copy(p[key])
      }
      m.food = !!p.food
    }
    return m
  })
  t.leaders = t.leaders.map((v, i) => (v === 0 ? t.party[5 * i].id : v))
  require(t.leaders.every((v, i) => !!leaderOf(t, i)))
  return t
}
function swap(i, j) {
  if (i === j) {
    manual = false
    render()
    return
  }
  const savedPos = $$('[data-slot]').map((n) => n.getBoundingClientRect())
  change(() => {
    const a = team.party
    ;[a[i], a[j]] = [a[j], a[i]]
    manual = false
    active = j
    if (group(i) !== group(j)) {
      if (team.leaders[group(i)] === a[j].id) team.leaders[group(i)] = a[i].id
      if (team.leaders[group(j)] === a[i].id) team.leaders[group(j)] = a[j].id
    }
  })
  if (!matchMedia('(prefers-reduced-motion:reduce)').matches)
    for (const [k, v] of [
      [i, j],
      [j, i],
    ]) {
      const a = savedPos[k],
        b = savedPos[v]
      $('[data-slot="' + v + '"]')?.animate(
        [
          { transform: 'translate(' + (a.x - b.x) + 'px,' + (a.y - b.y) + 'px)', zIndex: 4 },
          { transform: 'translate(0)', zIndex: 1 },
        ],
        { duration: 330, easing: 'cubic-bezier(.2,.8,.25,1.08)' },
      )
    }
}
function chooseSlot(i) {
  if (manual) return swap(active, i)
  if (active === i) return replaceDialog(i)
  active = i
  $$('.person').forEach((el, j) => el.classList.toggle('selected', i === j))
  $('.inspect').outerHTML = inspect()
  if (trackFilter === 1) $('.timeline').outerHTML = timeline()
}
let dragId = -1
document.addEventListener('dragstart', (e) => {
  let el = e.target.closest('[data-slot]')
  if (!el) return
  dragId = +el.dataset.slot
  e.dataTransfer.effectAllowed = 'move'
  e.dataTransfer.setData('text/plain', String(dragId))
  el.classList.add('drag')
})
document.addEventListener('dragover', (e) => {
  let el = e.target.closest('[data-slot]')
  if (!el || dragId < 0) return
  e.preventDefault()
  $$('.drop').forEach((n) => n.classList.remove('drop'))
  el.classList.add('drop')
})
document.addEventListener('drop', (e) => {
  let el = e.target.closest('[data-slot]')
  if (!el || dragId < 0) return
  e.preventDefault()
  swap(dragId, +el.dataset.slot)
  dragId = -1
})
document.addEventListener('dragend', () => {
  dragId = -1
  $$('.drag,.drop').forEach((n) => n.classList.remove('drag', 'drop'))
})
let tipTimer
document.addEventListener('pointerover', (e) => {
  const el = e.target.closest('[data-tip]'),
    tip = $('#tip')
  clearTimeout(tipTimer)
  tip.hidden = true
  if (!el || dlg.open) return
  tipTimer = setTimeout(() => {
    if (!el.isConnected || !el.matches(':hover')) return
    tip.textContent = el.dataset.tip
    tip.hidden = false
    const b = el.getBoundingClientRect(),
      w = tip.offsetWidth,
      h = tip.offsetHeight
    tip.style.left = Math.max(7, Math.min(b.left + (b.width - w) / 2, innerWidth - w - 7)) + 'px'
    tip.style.top = (b.bottom + h + 13 < innerHeight ? b.bottom + 7 : b.top - h - 7) + 'px'
  }, 430)
})
document.addEventListener('pointerout', (e) => {
  if (e.target.closest('[data-tip]')) {
    clearTimeout(tipTimer)
    $('#tip').hidden = true
  }
})
document.addEventListener('click', (e) => {
  const el = e.target.closest('[data-a]')
  if (!el) return
  const [act, k] = el.dataset.a.split('-'),
    i = Number(k),
    [v, id] = k?.split(':') || [],
    n = Number(v)
  if (dlg.open && ['tab', 'replay', 'frameLink', 'castLink'].includes(act)) dismiss()
  switch (act) {
    case 'supportReset': {
      const o = baseOptions(draft.code)
      for (let k in o) {
        const el = $('#opt_' + k)
        if (el) {
          if (el.type === 'checkbox') el.checked = !!o[k]
          else el.value = o[k]
        }
      }
      updateOptions()
      break
    }
    case 'audit':
      auditSlot = i
      active = i
      tab = 3
      auditSkill = ''
      render()
      break
    case 'auditAll':
      auditSkill = ''
      updateAudit(auditFrame)
      break
    case 'filterSkill': {
      const rec = report().support[team.party[auditSlot].id]
      const n = rec.skills[i][0]
      auditSkill = auditSkill === n ? '' : n
      updateAudit(auditFrame)
      break
    }
    case 'at':
      updateAudit(i, false)
      break
    case 'auditNext':
    case 'auditPrev': {
      const rec = report().support[team.party[auditSlot].id]
      const rows = rec.log.filter((e) => e[1] === 'cast' && (!auditSkill || auditSkill === e[2]))
      const back = act === 'auditPrev'
      const o = back ? rows.findLast((e) => e[0] < auditFrame) : rows.find((e) => e[0] > auditFrame)
      if (o) updateAudit(o[0], false)
      else toast(back ? '已到首条记录' : '已到末条记录')
      break
    }
    case 'tab':
      if (i === 3 && auditSlot !== active && !isD(team.party[active])) {
        auditSlot = active
        auditSkill = ''
      }
      tab = i
      manual = false
      if (i === 2 && !playTime) playTime = Math.min(32, team.sec * 16 - 1)
      render()
      break
    case 'close':
      closeEditor()
      break
    case 'slot':
      chooseSlot(i)
      break
    case 'exchange':
      manual = !manual
      if (manual) toast('选择要与 ' + nameAt(active) + ' 交换的成员')
      render()
      break
    case 'replace':
      replaceDialog(i)
      break
    case 'pick': {
      const old = team.party[editIndex]
      if (old.code === k) {
        dismiss()
        return
      }
      change(() => {
        const p = player(k, old.id)
        p.name = old.name
        p.x = old.x
        p.y = old.y
        team.party[editIndex] = p
        active = editIndex
      })
      break
    }
    case 'leader':
      leaderDialog(i)
      break
    case 'setLeader':
      if (team.leaders[n] === +id) dismiss()
      else if (team.party.slice(n * 5, n * 5 + 5).some((p) => p.id === +id))
        change(() => (team.leaders[n] = +id))
      break
    case 'save':
      saveDialog()
      break
    case 'saveNow': {
      const title = $('#name').value.trim()
      if (!title) {
        $('#problem').textContent = '请输入方案名称'
        return
      }
      if (saved.some((x) => x.title === title) && el.textContent !== '确认覆盖') {
        $('#problem').textContent = '已存在同名方案'
        el.textContent = '确认覆盖'
        $('#name').oninput = () => {
          el.textContent = '保存'
          $('#problem').textContent = ''
        }
        return
      }
      const error = storePlan(title)
      if (error) {
        $('#problem').textContent = error
        return
      }
      dismiss()
      toast('已保存到当前浏览器')
      render()
      break
    }
    case 'backupPlans':
      if (archive.raw != null) saveFile('团队方案原始存档.json', archive.raw)
      break
    case 'files':
      files()
      break
    case 'plans':
      plans()
      break
    case 'preset':
      change(() => {
        team = makeTeam(i)
      }, true)
      run(1)
      break
    case 'load':
      change(() => {
        team = copy(saved[i])
      }, true)
      break
    case 'history':
      history()
      break
    case 'record': {
      let item = historyList[i]
      change(() => {
        team = copy(item.t)
        result = item
      }, true)
      result = item
      render()
      break
    }
    case 'undo':
      if (undoList.length) {
        if (busy) cancelRun(false)
        let v = undoList.pop()
        team = v.t
        active = v.i
        impact = null
        result = historyList.find((h) => h.tag === fingerprint(team)) || result
        manual = false
        render()
      }
      break
    case 'import':
      $('#file').click()
      break
    case 'export':
      saveFile(team.title + '.json', JSON.stringify({ version: 2, team }, null, 2))
      dismiss()
      break
    case 'download':
      if (report())
        saveFile(
          team.title + '-模拟结果.json',
          JSON.stringify({
            version: 2,
            revision: 'd7f24f9',
            model: 'raid-macro-2',
            team,
            report: report(),
            seedFormula: 'seed+(id-1)*1000003+round*1000000007',
            rules,
            impact,
          }),
        )
      dismiss()
      break
    case 'exportLog':
      saveFile(
        team.title + '-首场.json',
        JSON.stringify({
          team,
          damageFields: ['frame', 'member', 'skill', 'damage', 'crit'],
          events: report().events,
          castFields: ['frame', 'member', 'line', 'skill'],
          casts: report().casts,
          links: report().links,
          support: report().support,
          locked: report().locked,
          rows: report().rows,
        }),
      )
      break
    case 'params':
      params(k)
      break
    case 'setParams':
      applyParams()
      break
    case 'single':
      run(1)
      break
    case 'run':
      run(team.count)
      break
    case 'cancel':
      cancelRun()
      break
    case 'track':
      trackFilter = i
      $('.timeline').outerHTML = timeline()
      break
    case 'rules':
      ruleDialog()
      break
    case 'shared':
      change(() => (team.shared = !team.shared))
      break
    case 'enable':
      change(() => {
        const s = lookup(n).emit[id]
        s.enabled = !s.enabled
      })
      break
    case 'allEffects':
      allEffects()
      break
    case 'effect':
      pause()
      effectDialog(k)
      break
    case 'applyEffect': {
      if (!valid()) return
      const m = team.party[editIndex],
        s = {
          ...m.emit[effectKey],
          enabled: $('#enabled').disabled ? m.emit[effectKey].enabled : $('#enabled').checked,
        }
      if ($('#scope')) s.scope = $('#scope').value

      change(() => {
        m.emit[effectKey] = s
        active = editIndex
      })
      break
    }
    case 'edit':
      editDialog(i)
      break
    case 'applyEdit':
      applyEdit()
      break
    case 'foodDefault':
    case 'foodClear':
      for (const box of $$('[data-personal]'))
        box.value = act === 'foodClear' ? '' : schools[draft.code]?.raidPermanents[box.dataset.personal] || ''
      break
    case 'manualStats':
      delete draft.loadout.manual
      delete draft.loadout.score
      for (const key of [...Object.keys(attrKeys), 'majorValue']) $('#' + key).readOnly = false
      el.dataset.a = 'resetStats'
      el.textContent = '恢复预设'
      toast('已切换为录入面板，装备特效保留')
      break
    case 'resetStats':
      for (const k in attrKeys) $('#' + k).value = schools[draft.code].attributes[k]
      break
    case 'toMacro':
      macroI = i
      bps = []
      drawMacro()
      break
    case 'line':
      macroDialog(n, +id)
      break
    case 'linked':
      linkedDialog()
      break
    case 'macros':
      macroDialog(active)
      break
    case 'editMacro': {
      const member = readMember()
      if (member) macroDialog(i, 0, member)
      break
    }
    case 'macro':
      macroDialog(i)
      break
    case 'saveMacros': {
      if (macroTeam.party.some((p) => !p.macro.trim())) {
        toast('宏不能为空')
        return
      }
      if (macroParent) {
        const parent = macroParent
        macroParent = null
        editDialog(parent.index, macroTeam)
        break
      }
      change(() => {
        team = macroTeam
        active = macroI
      })
      break
    }
    case 'resetMacro':
      $('#macro').value = defaultMacro(macroTeam.party[macroI].code)
      $('#macro').oninput()
      break
    case 'macroCheck':
      requestDebug('test')
      break
    case 'debug':
      requestDebug('start')
      break
    case 'continue':
      advance(true)
      break
    case 'step':
      advance(false)
      break
    case 'bp':
      bps = bps.includes(i) ? bps.filter((j) => j !== i) : [...bps, i]
      updateCode()
      break
    case 'impact':
    case 'source':
      if (report()) run(report().rounds, act === 'impact' ? k : k + ':*')
      else toast('请先运行当前配置')
      break
    case 'verify':
      verifyView()
      break
    case 'target':
      detail(i)
      break
    case 'duplicates':
      onlyDuplicates = !onlyDuplicates
      render()
      break
    case 'by':
      sourceSort = k
      render()
      break
    case 'castLink':
    case 'replay':
    case 'jump':
    case 'frameLink':
      logType = act === 'replay' ? 2 : act === 'frameLink' ? 1 : 0
      focusId = act === 'replay' ? i : 0
      playTime = act === 'jump' ? i * team.sec * 16 : ['frameLink', 'castLink'].includes(act) ? i : 0
      tab = 2
      render()
      break
    case 'play':
      play()
      break
    case 'frame':
      pause()
      seek(i)
      break
    case 'prev':
    case 'next': {
      pause()
      const a = replayLog(report())
      const find = (h) => !focusId || h[1] === focusId
      const frame =
        act === 'next'
          ? a.find((h) => h[0] > playTime && find(h))
          : a.findLast((h) => h[0] < playTime && find(h))
      seek(frame ? frame[0] : act === 'next' ? team.sec * 16 - 1 : 0)
      break
    }
    case 'logType':
      logType = i
      render()
      break
  }
})
dlg.addEventListener('click', (e) => {
  const b = dlg.getBoundingClientRect()
  if (
    e.target === dlg &&
    (e.clientX < b.left || e.clientX > b.right || e.clientY < b.top || e.clientY > b.bottom)
  )
    closeEditor()
})
dlg.addEventListener('cancel', (e) => {
  e.preventDefault()
  closeEditor()
})
document.addEventListener('input', (e) => {
  const el = e.target
  if (el.id === 'scrub') updateAudit(+el.value, false)
  if (el.id.startsWith('opt_')) updateOptions()
  if (el.id === 'seek') {
    pause()
    seek(+el.value)
  }
  if (el.id === 'search') {
    let found = 0
    for (let g of $$('.pickGroup')) {
      let n = 0
      for (let c of $$('.choice', g)) {
        c.hidden = !c.textContent.includes(el.value.trim())
        if (!c.hidden) n++
      }
      g.hidden = !n
      found += n
    }
    $('#none').hidden = !!found
  }
})
document.addEventListener('change', (e) => {
  if (e.target.id === 'focusId') {
    focusId = +e.target.value
    seek(playTime)
  }
})
$('#file').onchange = async (e) => {
  const file = e.target.files[0]
  e.target.value = ''
  if (!file) return
  try {
    if (file.size > 40e6) throw Error()
    const t = normalize(JSON.parse(await file.text()))
    change(() => (team = t), true)
    toast('方案已导入')
  } catch (error) {
    toast(
      error instanceof SyntaxError || error instanceof TypeError
        ? '文件无效，请检查团队方案'
        : error.message || '文件无效',
    )
  }
}
document.addEventListener('keydown', (e) => {
  if (dlg.open) {
    if ($('#macro') && ['F5', 'F10'].includes(e.key)) {
      e.preventDefault()
      advance(e.key === 'F5')
    } else if (e.key === 'Enter' && e.target.tagName === 'INPUT' && $('.foot .primary'))
      $('.foot .primary').click()
    return
  }
  if (e.key === 'Escape' && manual) {
    manual = false
    render()
  }
  if (e.key === 'F5') {
    e.preventDefault()
    if (e.shiftKey && busy) cancelRun()
    else run(team.count)
  }
  if ((e.ctrlKey || e.metaKey) && e.key === 's') {
    e.preventDefault()
    saveDialog()
  }
  if ((e.ctrlKey || e.metaKey) && e.key === 'z' && undoList.length) {
    e.preventDefault()
    $('[data-a="undo"]')?.click()
  }
})
readPlans()
createWorker()
render()
run(1, '', true)

if (archiveNotice()) toast(archiveNotice())
