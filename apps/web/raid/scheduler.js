function poolFor(url, notify, fail) {
  const pool = []
  // Only fully completed solo comparisons survive a roster edit. Keep single
  // and batch results separate, indexed by stable member ID.
  const baselines = [new Map(), new Map()]
  let generation = 0,
    closed = false,
    idleTimer
  const trim = () => pool.splice(1).forEach((w) => w.terminate())
  const terminate = () => {
    closed = true
    clearTimeout(idleTimer)
    pool.splice(0).forEach((w) => w.terminate())
  }
  const spawn = () => {
    const w = new Worker(url)
    w.onerror = (e) => {
      if (!closed) {
        terminate()
        fail(e)
      }
    }
    pool.push(w)
    return w
  }
  const main = spawn()
  // A small block can finish before every worker has acknowledged prepare.
  // Never forward late control messages to the UI as a completed report.
  const idle = ({ data }) => {
    if (!closed && (data.type === 'debug' || (data.type === 'error' && !data.jobId))) notify({ data })
  }
  main.onmessage = idle
  return {
    terminate,
    url,
    postMessage(data) {
      if (data.type === 'debug') {
        main.onmessage = idle
        main.postMessage(data)
        return
      }
      clearTimeout(idleTimer)
      const jobId = ++generation
      const { rounds, t, omit } = data
      const full = !omit
      const started = performance.now()
      const size = Math.min(rounds, Math.max(1, navigator.hardwareConcurrency || 4), 12)
      let input, baseline
      const paired = full && t.shared
      const cache = baselines[Number(rounds > 1)]
      const keys = new Map(),
        reused = new Map()
      const total = { rounds, team: 0, base: 0, data: {}, workers: size }
      const coverage = new Map()
      let done = 0,
        next = 0
      const feed = (w) => {
        if (next >= rounds) return
        const count = Math.min(
          rounds - next,
          Math.max(1, Math.min(64, Math.floor((rounds - next) / (size * 3)))),
        )
        w.postMessage({ type: 'block', jobId, start: next, size: count, paired })
        next += count
      }
      const finish = () => {
        const first = total.first
        const scale = t.sec * rounds
        if (paired) {
          for (const [id, key] of keys) {
            const member = total.data[id]
            if (reused.has(id)) member.solo = reused.get(id)
            cache.set(id, { key, damage: member.solo })
          }
          total.reusedBaselines = reused.size
        }
        for (const v of Object.values(total.data)) {
          v.dps = v.dmg / scale
          v.base = v.solo / scale
          total.team += v.dmg
          total.base += v.solo
        }
        total.team /= scale
        total.base /= scale
        if (full) {
          total.timerBlocks = first.timerBlocks
          total.events = first.events.sort((a, b) => a[0] - b[0] || a[1] - b[1])
          total.casts = first.casts
          total.support = first.support
          total.locked = first.locked
          total.links = first.links.sort((a, b) => a[0] - b[0])
          total.rows = fromTrace(t, first, omit)
          total.verify = first.values.map(([id, damage]) => {
            const traced = total.events.reduce((sum, h) => sum + (h[1] === id ? h[3] : 0), 0)
            return { id, damage, traced, match: damage === traced }
          })
          total.requests = first.values.map(([id]) => ({ id, team: input.party.find((p) => p.id === id) }))
          total.inputs = { withTeam: input, withoutTeam: baseline }
          for (const row of total.rows)
            row.avg = (coverage.get(row.who * 128 + row.idx) || 0) / (scale * 16 * Math.max(1, row.pool))
        }
        if (full) total.display = displayRows(total.rows, t, coverage, rounds)
        delete total.first
        total.elapsed = (performance.now() - started) / 1000
        // Reuse loaded WASM modules between edits, releasing idle workers
        // after a short pause. Never retain the completed report in handlers.
        for (const w of pool) w.onmessage = null
        main.onmessage = idle
        idleTimer = setTimeout(trim, 30000)
        notify({ data: { type: data.type, omit, result: total } })
      }
      const handle =
        (w) =>
        ({ data: d }) => {
          if (closed || d.type === 'ready' || (d.jobId && d.jobId !== jobId)) return
          if (d.type === 'error') {
            trim()
            main.onmessage = idle
            notify({ data: d })
            return
          }
          if (d.type === 'inputs') {
            input = d.input
            baseline = d.baseline
            let baselineMask = 0
            if (paired) {
              const roots = baseline.mechanics.filter((event) => event[1] === '定身')
              for (const a of baseline.party) {
                if (!schools[a.code]) continue
                const key = JSON.stringify([
                  rounds,
                  baseline.sec,
                  a.code,
                  a.seed,
                  a.macro,
                  a.config,
                  roots,
                  a.resist,
                ])
                keys.set(a.id, key)
                const saved = cache.get(a.id)
                if (saved?.key === key) reused.set(a.id, saved.damage)
                else baselineMask |= 1 << (a.id - 1)
              }
            }
            const compileRotations = rounds >= 2 * size
            for (const worker of activeWorkers)
              worker.postMessage({ type: 'prepare', jobId, input, baselineMask, compileRotations })
            return
          }
          if (d.type === 'configured') {
            feed(w)
            return
          }
          if (d.type !== 'stats') {
            notify({ data: d })
            return
          }
          if (d.part.first) total.first = d.part.first
          for (const [id, damage, base, skills] of d.part.stats.members) {
            const p = (total.data[id] ??= { dmg: 0, solo: 0, skills: {} })
            p.dmg += damage
            p.solo += base
            if (full)
              for (const [name, [d, count, crit]] of Object.entries(skills)) {
                const s = (p.skills[name] ??= { name, d: 0, count: 0, crit: 0 })
                s.d += d
                s.count += count
                s.crit += crit
              }
          }
          for (const [id, idx, n] of d.part.stats.coverage) {
            let key = id * 128 + idx
            coverage.set(key, (coverage.get(key) || 0) + n)
          }
          done += d.size
          if (done === rounds) finish()
          else {
            feed(w)
            notify({ data: { type: 'progress', n: done, rounds } })
          }
        }
      while (pool.length < size) spawn()
      const activeWorkers = pool.slice(0, size)
      for (const w of activeWorkers) w.onmessage = handle(w)
      main.postMessage({ type: 'inputs', jobId, request: requestFor(t, omit), full })
    },
  }
}
