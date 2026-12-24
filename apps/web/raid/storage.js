// Preserve the original entries until an explicit save succeeds. Never serialize
// a filtered view back over entries from a different version or another tab.
const archive = { raw: null, entries: [], rejected: 0, blocked: false }

function readPlans() {
  try {
    archive.raw = localStorage.getItem(key)
    const records = archive.raw === null ? [] : JSON.parse(archive.raw)
    if (!Array.isArray(records)) throw Error()
    for (const source of records) {
      let plan
      try {
        plan = normalize(source)
        saved.push(plan)
      } catch {
        archive.rejected++
      }
      archive.entries.push({ source, plan })
    }
  } catch {
    archive.blocked = true
  }
}

function archiveNotice() {
  if (archive.blocked) return '本地存档无法读取，已暂停写入'
  return archive.rejected ? `已保留 ${archive.rejected} 份无法读取的方案` : ''
}

function storePlan(title) {
  if (archive.blocked) return archiveNotice()
  const source = copy({ ...team, title })
  let plan
  try {
    plan = normalize(source)
  } catch (error) {
    return error.message || '请检查团队配置'
  }
  const next = [{ source, plan }, ...archive.entries.filter((e) => e.plan?.title !== title)]
  const data = JSON.stringify(next.map((e) => e.source))
  try {
    if (localStorage.getItem(key) !== archive.raw) return '存档已在其他页面更改，请先导出当前方案并刷新'
    localStorage.setItem(key, data)
  } catch {
    return '保存失败，请导出当前方案'
  }
  archive.raw = data
  archive.entries = next
  saved = next.flatMap((e) => (e.plan ? [e.plan] : []))
  team.title = title
  return ''
}
