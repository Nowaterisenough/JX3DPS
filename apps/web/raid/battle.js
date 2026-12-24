let runtime
function fight(request) {
  const r = JSON.parse(runtime.ccall('raid_request', 'string', ['string'], [JSON.stringify(request)]))
  if (r.error) throw Error(r.error)
  return r
}
async function init() {
  const bytes = Uint8Array.from(atob(binary), (c) => c.charCodeAt(0))
  runtime = await Module({
    instantiateWasm(imports, receive) {
      receive(new WebAssembly.Instance(new WebAssembly.Module(bytes), imports))
    },
  })
  self.postMessage({ type: 'ready' })
}
let ready = init().catch((e) => {
  self.postMessage({ type: 'error', message: String(e) })
  throw e
})
self.onmessage = async ({ data: d }) => {
  await ready
  const { t, jobId } = d
  try {
    if (d.type === 'inputs') {
      const input = fight(d.request)
      const baseline = d.full ? fight({ team: { ...d.request.team, shared: false } }) : null
      self.postMessage({ type: 'inputs', jobId, input, baseline })
    } else if (d.type === 'prepare') {
      fight({ prepare: d.input, baselineMask: d.baselineMask, compileRotations: d.compileRotations })
      self.postMessage({ type: 'configured', jobId })
    } else if (d.type === 'block') {
      const part = fight({ start: d.start, size: d.size, paired: d.paired })
      self.postMessage({ type: 'stats', jobId, part, size: d.size })
    } else if (d.type === 'debug') {
      const r = fight({ team: t, watch: t.party[d.i].id })
      self.postMessage({ type: 'debug', state: r.debug, action: d.action, token: d.token })
    }
  } catch (e) {
    self.postMessage({ type: 'error', jobId, message: e.message, action: d.action, token: d.token })
  }
}
