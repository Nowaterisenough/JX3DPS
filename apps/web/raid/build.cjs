// Read the published engine metadata at build time. The offline page needs no server.
const fs = require('node:fs')
const path = require('node:path')
const { pathToFileURL } = require('node:url')
const [soloFile, raidFile, output] = process.argv.slice(2)
const root = path.resolve(__dirname, '../../..')
process.chdir(__dirname)
async function build() {
  const solo = await (await import(pathToFileURL(soloFile))).default()
  const session = solo._jx3dps_create()
  const metadata = JSON.parse(
    solo.ccall('jx3dps_call', 'string', ['number', 'string'], [session, JSON.stringify({ op: 'schools' })]),
  )
  solo._jx3dps_destroy(session)
  const wasm = await (await import(pathToFileURL(raidFile))).default()
  const definitions = JSON.parse(wasm.ccall('raid_request', 'string', ['string'], ['{"catalog":true}']))
  const schools = Object.fromEntries(metadata.map((s) => [s.code, s]))
  const read = (p) => fs.readFileSync(p, 'utf8'),
    enc = (p) => fs.readFileSync(p).toString('base64'),
    json = (p) => JSON.parse(read(p))
  const js = [
    'model.js',
    'scheduler.js',
    'common.js',
    'storage.js',
    'team.js',
    'analysis.js',
    'settings.js',
    'panels.js',
    'support-ui.js',
    'events.js',
  ]
    .map(read)
    .join('\n')
  const icons = json('vectors.json')
  const catalog = root + '/apps/desktop/data/',
    skill = json(catalog + 'skill_icons50.json'),
    leg = json(catalog + 'icons.json')
  skill.tx = { ...leg[0], ...skill.tx }
  skill.mw = { ...leg[1], ...skill.mw }
  const portraits = json('portraits.json')
  const DB = definitions.roles
  delete definitions.roles
  for (const [code, role] of Object.entries(DB)) Object.assign(role, { code, id: portraits[code] })
  const art = {}
  for (const directory of [root + '/data/images/JX3/Icons', catalog + 'team', 'icons']) {
    for (const file of fs
      .readdirSync(directory)
      .filter((f) => f.endsWith('.png'))
      .sort())
      art[file.slice(0, -4)] = enc(path.join(directory, file))
  }
  const config = {
    DB,
    schools,
    definitions,
    supportCatalog: json(catalog + 'raid_support50.json').profiles,
    art,
    sheet: json(catalog + 'season50_icons.json'),
    supportSheet: json(catalog + 'raid_icons.json'),
    SK: skill,
    SVG: icons,
    talents: json(catalog + 'talents50.json').profiles,
  }
  const worker = [
    read(raidFile)
      .replace(/export default Module;?/, '')
      .replaceAll('import.meta.url', 'self.location.href'),
    'const binary="' + enc(raidFile.replace(/\.mjs$/, '.wasm')) + '";',
    read('battle.js'),
  ].join('\n')
  const html = `<!doctype html><html lang="zh-CN">
<head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><meta name="color-scheme" content="dark">
<title>JX3DPS · 25 人团队</title><style>@font-face{font-family:Inter;src:url(data:font/woff2;base64,${enc('inter.woff2')});font-weight:100 900}
.ico.sheet{background-image:url(data:image/png;base64,${enc(catalog + 'season50_icons.png')});background-size:2400% 4400%}
.ico.supportSheet{background-image:url(data:image/png;base64,${enc(catalog + 'raid_icons.png')});background-size:1600% 1500%}
${read('style.css')}
</style></head>
<body><div id="app"></div><dialog id="dlg"></dialog><div id="tip" hidden></div><div id="toast" role="status"></div><input type="file" hidden id="file" accept="application/json,.json">
<template id="art">${read('mountain.svg')}</template>
<script type="module">
const {${Object.keys(config).join(',')}}=${JSON.stringify(config).replace(/<\//g, '<\\/')}
const workerCode=${JSON.stringify(worker).replace(/<\//g, '<\\/')}
${js}
</script>
<!-- ${read('LICENSE-Inter')} ${read('LICENSE-lucide')} ${read(root + '/LICENSE')} -->
</body></html>`
  fs.writeFileSync(output, html)
}
build().catch((error) => {
  console.error(error)
  process.exitCode = 1
})
