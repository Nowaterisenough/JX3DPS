'use strict'
const fps = 16
const copy = (x) => JSON.parse(JSON.stringify(x))
const matchesSchool = (r, p) =>
  !r.kind || DB[p.code].kind === r.kind || (r.targetDefense && DB[p.code].hasPhysicalHit)
const isD = (m) => DB[m.code].role === 'dps'
const group = (i) => Math.floor(i / 5)
const roleNames = { tank: '坦克', heal: '治疗', dps: '输出' }
const { formations, supportMacros, fieldsBy, supportHelp, presetCodes, presetNames, maxPhases } = definitions
const attrKeys = {
  attack_base: '基础攻击',
  attack_by_class: '心法攻击',
  crit: '会心等级',
  crit_power: '会效等级',
  overcome: '破防等级',
  strain: '无双等级',
  haste: '加速等级',
  weapon: '武器伤害',
}
const num = (label, initial, min, max, unit = '') => ({ label, initial, min, max, unit })
const baseOptions = (c) => {
  const fields = fieldsBy[c]
  if (!fields) return {}
  const x = { primary: DB[c].role === 'tank' ? 9600 : 4500, haste: 0, target: 0 }
  for (const [k, s] of Object.entries(fields)) x[k] = s.initial
  return x
}
const layerDiv = Object.fromEntries(definitions.rules.map((r) => [r.k, r.divisor]))
const radius = Object.fromEntries(definitions.rules.map((r) => [r.k, r.radius]))
function effectiveOptions(p) {
  const opt = { ...p.opt }
  if (!isD(p))
    for (const [key, name] of Object.entries(p.permanents || {})) {
      if (key === '阵法') continue
      const o = definitions.foods[DB[p.code].role][key]?.[name]
      if (!o) throw Error('无效的辅助消耗品')
      opt.primary += o.primary
      opt.haste += o.haste
    }
  return opt
}
const layerCount = (p, k) =>
  layerDiv[k] ? Math.min(100, Math.floor(effectiveOptions(p).primary / layerDiv[k])) : 1
function allows(p, key) {
  const r = ruleBy(key)
  if (r.requiredTalent && !p.tal.includes(r.requiredTalent)) return false
  if (r.selfOnlyTalent && p.tal.includes(r.selfOnlyTalent)) return false
  if (key === 'mist') return !!p.talentIds?.length && !p.talentIds.includes('28678')
  const id = r.talentId || r.actionTalentId
  if (id && p.talentIds?.length && !p.talentIds.includes(id)) return false
  if (r.actionTalentId && !p.talentIds?.length && p.opt.talentAction === 0) return false
  const o = p.opt
  if (key === 'gu' || key === 'pozhen') {
    const replaced = p.talentIds?.length ? p.talentIds.includes('42574') : !!o.pozhen
    return (key === 'pozhen') === replaced
  }
  if (p.code === 'mz') {
    if (key === 'sheng') return o.prayer === 1
    if (key === 'normal') return o.prayer === 0 || o.prayer === 3
    if (key === 'jie') return !o.flame
  }
  if (p.code === 'tl' && ['jing', 'feng'].includes(key)) return key === 'jing' ? !!o.wind : !o.wind
  return true
}
const targetFor = (t, p) => t.party.find((m) => isD(m) && m.id === p.opt.target) || t.party.find(isD)
const yards = (p, m) => Math.hypot(p.x - m.x, p.y - m.y)

const defaultMacro = (c) => schools[c]?.macro.trim() || supportMacros[c]
const rules = definitions.rules.map((r) => ({
  ...r,
  len: r.frames / fps,
  auto: true,
  self: r.scope === 'self',
  stack: r.divisor ? 1 : 0,
}))
const formScope = (r) => (r.scope === 'self' ? '阵眼本人' : r.scope === 'raid6' ? '全团随机 6 人' : '本队')
const ruleBy = (k) => rules.find((r) => r.k === k)
const forCode = (c) => rules.filter((r) => r.from.includes(c))
const defaultsFor = (r, c) => ({ enabled: r.defaultEnabled !== false, scope: r.scope || 'raid', stacks: 100 })
function rowsFor(t, omit = '') {
  if (!t.shared) return []
  const rows = []
  for (const r of rules)
    t.party.forEach((src, i) => {
      const set = src.emit[r.k],
        id = src.id + ':' + r.k
      if (
        !set?.enabled ||
        !allows(src, r.k) ||
        omit === id ||
        omit === 'all:' + r.k ||
        omit === src.id + ':*' ||
        (r.form && (t.leaders[group(i)] !== src.id || omit === src.id + ':formation'))
      )
        return
      const anchor = targetFor(t, src)
      const center = r.k === 'meng' && anchor ? anchor : src
      const dst = t.party.filter((m, j) => {
        if (r.self && m.id !== src.id) return false
        if (m.id === src.id && !r.form) return false
        if (['piao', 'mist', 'zhonghe'].includes(r.k) && !isD(m)) return false
        if (radius[r.k] && yards(center, m) > radius[r.k]) return false
        if (isD(m) && !matchesSchool(r, m)) return false
        if (r.scope === 'party' && group(i) !== group(j)) return false
        if (r.form && r.scope === 'raid6') return true
        if (r.form || set.scope === 'party') return group(i) === group(j)
        if (set.scope.startsWith('g')) return group(j) === +set.scope.slice(1)
        if (set.scope.startsWith('p')) return m.id === +set.scope.slice(1)
        return true
      })
      rows.push({
        ...r,
        pool: dst.filter(isD).length,
        id,
        src: i,
        who: src.id,
        dst: dst.filter(isD).map((o) => o.id),
        mask: dst.reduce((v, p) => v | (1 << (p.id - 1)), 0),
        spans: [],
        stacks: layerCount(src, r.k),
      })
    })
  return rows
}
// All combat inputs and exclusions are resolved by the shared C++ Request.
function requestFor(team, omit) {
  if (!omit) return { team }
  const [id, effect] = omit.split(':')
  const excludeId = id === 'all' ? -1 : Number(id)
  const excludeEffect = effect === 'formation' ? -2 : effect === '*' ? -1 : ruleBy(effect).idx
  return { team, excludeId, excludeEffect }
}
function fromTrace(t, res, omit) {
  let rows = rowsFor(t, omit).filter((r) => r.trigger !== 'incoming' || t.mechanics?.length)
  for (const r of rows) {
    const events = res.emissions.filter((e) => e[0] === r.who && e[1] === r.idx)
    r.events = events
    r.locked = (res.locked || []).filter((x) => x[0] === r.who && x[1] === r.idx)
    r.spans = union(events.map((o) => o.slice(2, 4)))
    r.candidates = r.dst
    r.dst = r.dst.filter((id) => events.some((e) => e[4] & (1 << (id - 1))))
  }
  for (let r of rows) {
    const effective = ['normal', 'sheng'].includes(r.k)
      ? res.effectivePrayers
      : r.nativePriority
        ? res.effectiveFields
        : null
    const events = effective ? effective.filter((e) => e[0] === r.who && e[1] === r.idx) : r.events
    r.byId = {}
    for (let id of r.candidates) {
      const intervals = union(events.filter((e) => e[4] & (1 << (id - 1))).map((e) => [e[2], e[3]]))
      r.byId[id] = intervals
    }
    r.dst = r.dst.filter((id) => r.byId[id]?.length)
    r.spans = r.instant ? r.events.map((e) => [e[2], e[2] + 1]) : union(Object.values(r.byId).flat())
  }
  return metricRows(rows, t)
}
function rangesFor(r, id) {
  if (!id) return r.spans
  return (
    r.byId?.[id] || union((r.events || []).filter((e) => e[4] & (1 << (id - 1))).map((e) => e.slice(2, 4)))
  )
}
function player(code, id) {
  const p = {
    code,
    id,
    x: 0,
    y: 0,
    opt: baseOptions(code),
    name: '',
    emit: {},
    macro: defaultMacro(code),
    delay: 0,
    block: 100,
  }
  for (const r of forCode(code)) p.emit[r.k] = defaultsFor(r, code)
  if (isD(p)) {
    const sc = schools[code]
    Object.assign(p, {
      macro: sc.macro.trim(),
      stats: { ...sc.attributes },
      tal: [...sc.defaultTalents],
      recipes: [...sc.defaultRecipes],
      equipment: [...sc.defaultEquipment],
      delay: 0,
      food: false,
    })
  }
  return p
}
function makeTeam(n = 0) {
  const party = presetCodes[n].split(' ').map((s, i) => player(s, i + 1))
  if (n === 3) {
    party[1].macro = supportMacros.mz.replace('/cast 朝圣言', '/cast [buff:团·仙王蛊鼎] 朝圣言')
    party[6].macro = party[6].macro.replace('/use 风·灭虚', '/use [buff:团·圣浴明心] 风·灭虚')
  }
  return {
    title: presetNames[n],
    party,
    leaders: Array.from({ length: 5 }, (_, j) => party[j * 5].id),
    sec: 300,
    count: 10,
    seed: 42,
    level: 54,
    shield: 6592,
    dist: 4,
    phases: [],
    mechanics: [],
    resist: 0,
    shared: true,
  }
}
const titleOf = (p) => p.name || DB[p.code].name
const leaderOf = (t, g) =>
  t.party.find((p, i) => p.id === t.leaders[g] && group(i) === g && formations[p.code])
const slotOf = (t, p) => t.party.indexOf(p)
function union(spans) {
  let out = []
  for (const [x, y] of spans.slice().sort((a, b) => a[0] - b[0])) {
    const prev = out.at(-1)
    if (prev && x <= prev[1]) prev[1] = Math.max(prev[1], y)
    else out.push([x, y])
  }
  return out
}
const spanSize = (spans) => union(spans).reduce((a, [s, e]) => a + e - s, 0)
function metricRows(rows, t) {
  const map = new Map()
  for (const r of rows) {
    if (!map.has(r.k)) map.set(r.k, [])
    map.get(r.k).push(r)
  }
  return rows.map((r) => {
    const peers = map.get(r.k).filter((v) => v !== r)
    let duplicate = 0,
      targets = r.dst.length
    for (const id of r.dst) {
      const a = peers
        .filter((v) => v.dst.includes(id) && (!r.stack || v.stacks >= r.stacks))
        .flatMap((v) => rangesFor(v, id))
      const spans = rangesFor(r, id)
      duplicate += spanSize(spans) + spanSize(a) - spanSize([...spans, ...a])
    }
    return {
      ...r,
      cover:
        r.dst.reduce((sum, id) => sum + spanSize(rangesFor(r, id)), 0) /
        Math.max(1, r.pool || r.dst.length) /
        t.sec /
        fps,
      overlap: targets ? duplicate / (targets * fps) : 0,
    }
  })
}

function displayRows(rows, t, coverage, rounds) {
  const grouped = new Map()
  for (const r of rows) {
    const key = r.form && r.scope !== 'raid6' ? r.id : r.k
    if (!grouped.has(key)) grouped.set(key, [])
    grouped.get(key).push(r)
  }
  return [...grouped.values()].map((parts) => {
    const row = parts[0]
    if (parts.length === 1) return row
    const dst = [...new Set(parts.flatMap((r) => r.dst))]
    const eligible = [...new Set(parts.flatMap((r) => r.candidates || r.dst))]
    const byId = Object.fromEntries(dst.map((id) => [id, union(parts.flatMap((r) => rangesFor(r, id)))]))
    const spans = union(Object.values(byId).flat())
    const total = Object.values(byId).reduce((n, v) => n + spanSize(v), 0)
    const overlap =
      parts.reduce((n, r) => n + r.dst.reduce((v, id) => v + spanSize(rangesFor(r, id)), 0), 0) - total
    const divisor = t.sec * 16 * Math.max(1, eligible.length)
    return {
      ...row,
      id: 'all:' + row.k,
      parts,
      dst,
      byId,
      spans,
      who: 0,
      overlap: overlap / (16 * Math.max(1, dst.length)),
      cover: total / divisor,
      avg: (coverage?.get(row.idx) || 0) / (divisor * (rounds || 1)),
      events: parts.flatMap((r) => r.events || []),
      source: coverage ? parts.filter((r) => r.events?.length).length + ' 人施放' : parts.length + ' 个来源',
    }
  })
}

function validatePhases(phases, seconds) {
  if (!Array.isArray(phases) || phases.length > maxPhases) throw Error(`首领气血阶段不能超过 ${maxPhases} 段`)
  let previous = 0
  for (const phase of phases) {
    if (
      !Array.isArray(phase) ||
      phase.length !== 2 ||
      !Number.isInteger(phase[0]) ||
      phase[0] <= previous ||
      phase[0] >= seconds
    )
      throw Error('首领气血阶段须从第 1 秒起按时间递增，并早于战斗结束')
    if (!Number.isFinite(phase[1]) || phase[1] < 1 || phase[1] > 100)
      throw Error('首领气血须在 1% 至 100% 之间')
    previous = phase[0]
  }
}

function recipeIssue(school, recipes) {
  const totals = new Map()
  for (const name of recipes) {
    const skill = school.recipeGroups[name]
    if (!skill) continue
    totals.set(skill, (totals.get(skill) || 0) + 1)
    if (totals.get(skill) > 4) return skill + '最多选择四本秘籍'
  }
  return ''
}

// IDs are authoritative when present. Legacy exports only have the derived fields.
function bookValues(code, ids) {
  if (!Array.isArray(ids) || new Set(ids).size !== ids.length) throw Error('辅助秘籍列表无效')
  const remaining = new Set(ids)
  const values = {}
  for (const [skill, options] of Object.entries(supportCatalog[code].books)) {
    let count = 0
    for (const entry of options) {
      if (entry.field) values[entry.field] ??= 0
      if (!remaining.delete(entry.id)) continue
      if (++count > 4) throw Error(skill + '最多选择四本秘籍')
      if (entry.field) values[entry.field] += entry.value
    }
  }
  if (remaining.size) throw Error('存在不适用于该心法的秘籍')
  return values
}
