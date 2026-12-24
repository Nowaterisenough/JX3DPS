const helpSkills = {
  tl: '号令三军　任驰骋　下马　乘龙箭　龙吟　穿云　龙牙　撼如雷',
  mz: '朝圣言　戒火斩　烈日斩　银月斩　赤日轮　幽月轮　净世破魔击·日　净世破魔击·月',
  tg: '寒啸千军　盾挡　盾壁　盾墙　收盾墙　盾飞　盾回　盾刀　盾击　盾猛　盾压　绝刀　斩刀',
  xs: '普渡四方　韦陀献杵　大狮子吼　拿云式',
  bt: '仙王蛊鼎　鼎佑苍生　冰蚕牵丝　醉舞九天',
  ys: '名动四方　婆罗门　上元点鬟　左旋右转　王母挥袂　回雪飘摇',
  lj: '彼针　握针　提针　长针　落子无悔',
  xz: '商　角　宫',
  ls: '逐云寒蕊　千枝绽蕊　千枝伏藏　白芷含芳　龙葵自苦　七情和合',
}
function colorText(src) {
  return (
    src
      .split('\n')
      .map((line) =>
        line.trim().startsWith('#')
          ? '<i>' + esc(line) + '</i>'
          : line
              .split(/(\/\w+|\[.*?\]|^macro\b)/g)
              .map((t) =>
                t.startsWith('[')
                  ? '<span>' + esc(t).replace(/(\b\w+:|\d+|&amp;|&gt;|&lt;|\|)/g, '<b>$1</b>') + '</span>'
                  : /^\/|^macro/.test(t)
                    ? '<strong>' + esc(t) + '</strong>'
                    : esc(t),
              )
              .join(''),
      )
      .join('\n') + '\n'
  )
}
let macroParent = null
function closeEditor() {
  if (!macroParent) return dismiss()
  const { index, before } = macroParent
  macroParent = null
  editDialog(index, before)
}
function macroDialog(i, line = 0, member = null) {
  macroParent = member ? { index: i, before: memberDraft } : null
  if (member) memberDraft.party[i] = member
  macroTeam = copy(member ? memberDraft : team)
  macroI = i
  bps = line ? [line] : []
  drawMacro()
}
function drawMacro() {
  debugSteps = []
  step = -1
  debugToken++
  const p = macroTeam.party[macroI],
    s = schools[p.code]
  const prev = $('.macroList')?.scrollTop
  const list = macroTeam.party
    .map((m, i) =>
      btn(
        'toMacro-' + i,
        `<small>${String(i + 1).padStart(2, '0')}</small>${face(m, 23)}${esc(titleOf(m))}<span class="fill"></span>${m.macro !== team.party[i].macro ? '<i class="modified"></i>' : ''}`,
        'listRow ' + (i === macroI ? 'sel' : ''),
      ),
    )
    .join('')
  const skills = s ? s.skills.join('　') : helpSkills[p.code]
  const examples = forCode(p.code)
    .map((n) => n.name)
    .join('、')
  pop(
    '团队宏 <em>25 人</em>',
    `<div class="macroLayout"><div class="macroList">${list}</div><div class="macroMain">
 <div class="row editorTools">${face(p, 28)}<b>${esc(titleOf(p))}</b><span class="fill"></span>${btn('debug', ic('Bug', 15) + '调试', 'text')}${btn('step', ic('StepForward', 15) + '单步', 'text', '单步 · F10')}${btn('continue', ic('Play', 14) + '继续', 'text', '下一个断点 · F5')}${ib('resetMacro', 'RotateCcw', '恢复该心法默认宏')}</div>
 <div class="editor"><div class="gutter"><div></div></div><div class="code"><div id="line" hidden></div><pre></pre><textarea id="macro" spellcheck="false" wrap="off" aria-label="成员宏" maxlength="12000">${esc(p.macro)}</textarea></div></div>
 <div class="row diag"><span id="debugInfo">点击行号设置断点</span><span class="fill"></span><small id="bpCount"></small></div>
 <div class="macroHelp"><b>可用招式</b><p>${esc(skills)}</p>${examples ? '<b>关联增益</b><p>' + examples + '</p>' : ''}<b>队友联动</b><p><code>/cast [buff:团·仙王蛊鼎] ${s ? s.skills[0] : helpSkills[p.code].split('　')[0]}</code></p></div>
 </div></div>`,
    btn('macroCheck', ic('ListChecks') + '检查宏', 'text') +
      '<span class="fill"></span>' +
      confirmBtn('saveMacros', macroParent ? '返回角色配置' : '应用修改'),
    970,
  )
  const a = $('#macro')
  a.onscroll = syncMacro
  a.oninput = () => {
    p.macro = a.value
    debugSteps = []
    step = -1
    debugToken++
    $('#debugInfo').className = ''
    $('#debugInfo').textContent = '已修改'
    updateCode()
  }
  updateCode()
  if (bps.length) a.scrollTop = Math.max(0, (bps[0] - 4) * 26)
  const el = $('.macroList')
  if (prev != null) el.scrollTop = prev
  if (
    $('.sel', el).offsetTop - el.offsetTop < el.scrollTop ||
    $('.sel', el).offsetTop - el.offsetTop + 42 > el.scrollTop + el.clientHeight
  )
    $('.sel', el).scrollIntoView({ block: 'center' })
}
function updateCode() {
  const src = $('#macro').value
  $('.code pre').innerHTML = colorText(src)
  $('.gutter>div').innerHTML = src
    .split('\n')
    .map((v, i) => btn('bp-' + (i + 1), i + 1, bps.includes(i + 1) ? 'marked' : '', '切换断点'))
    .join('')
  $('#bpCount').textContent = bps.length + ' 个断点'
  if (step < 0) $('#line').hidden = true
  syncMacro()
}
function syncMacro() {
  const a = $('#macro')
  $('.code pre').style.transform = 'translate(' + -a.scrollLeft + 'px,' + -a.scrollTop + 'px)'
  $('.gutter>div').style.transform = 'translateY(' + -a.scrollTop + 'px)'
  if (debugSteps[step])
    $('#line').style.transform = 'translateY(' + ((debugSteps[step][1] - 1) * 26 - a.scrollTop) + 'px)'
}
function requestDebug(action) {
  if (busy) {
    toast('请先结束运行')
    return
  }
  $('#debugInfo').className = ''
  $('#debugInfo').textContent = '编译并执行团队宏…'
  worker.postMessage({ type: 'debug', action, t: macroTeam, i: macroI, token: ++debugToken })
}
function debugDone(d) {
  if (d.token !== debugToken || !$('#macro')) return
  if (d.action === 'test') {
    $('#debugInfo').textContent = '宏检查通过'
    return
  }
  debugSteps = d.state
  step = -1
  advance(d.action === 'continue' || (d.action === 'start' && bps.length))
}
function advance(go) {
  if (!debugSteps.length) return requestDebug(go ? 'continue' : 'step')
  let next = step + 1
  if (go && bps.length) {
    while (
      next < debugSteps.length &&
      (!bps.includes(debugSteps[next][1]) ||
        (next &&
          debugSteps[next][0] === debugSteps[next - 1][0] &&
          debugSteps[next][1] === debugSteps[next - 1][1]))
    )
      next++
  } else if (go) next = debugSteps.length
  if (next >= debugSteps.length) {
    $('#debugInfo').textContent = debugSteps.length >= 45000 ? '已到调试记录上限' : '本场执行结束'
    $('#line').hidden = true
    step = -1
    return
  }
  step = next
  const [t, l, c, ok, reason, q] = debugSteps[step]
  const why = [
    '未施放',
    '运功中',
    '引导中',
    '调息中',
    '公共调息',
    '资源不足',
    '充能不足',
    '超出距离',
    '缺少奇穴',
    '前置状态不足',
  ]
  $('#debugInfo').textContent =
    fmt(t / 16) +
    '　' +
    t +
    ' 帧　' +
    l +
    ' 行　' +
    (c ? (ok ? '条件成立' : '条件不成立') : ok ? '施放成功' : why[reason] || '已跳过') +
    (supportStats[macroTeam.party[macroI].code] || [])
      .slice(0, 2)
      .map((n, i) => '　' + n + ' ' + debugSteps[step][5 + i])
      .join('')
  const a = $('#macro')
  $('#line').hidden = false
  if (l * 26 - a.scrollTop > a.clientHeight - 10 || (l - 1) * 26 < a.scrollTop)
    a.scrollTop = Math.max(0, (l - 4) * 26)
  syncMacro()
}
