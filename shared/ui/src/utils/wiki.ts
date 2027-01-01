import { pinyin } from 'pinyin-pro'
import { fetchRemoteText, type RemoteTextResult } from '../composables/useAclClient'
import wikiTutorialTitles from '../data/wikiTutorials.json'
import wikiRecipeRows from '../data/wikiRecipes.json'

export type TutorialCategory = 'recipe' | 'survival' | 'build' | 'farm' | 'redstone' | 'command' | 'mod' | 'bedrock'

export interface TutorialRecipe {
  station: string
  kind: 'shaped' | 'shapeless' | 'cooking' | 'stonecutting' | 'smithing'
  grid?: string[]
  ingredients: Array<[string, number]>
  outputCount: number
  time?: number
  order?: string[]
}

export interface TutorialEntry {
  id: string
  title: string
  aliases: string[]
  category: TutorialCategory
  categoryLabel: string
  summary: string
  steps: string[]
  source: 'acl' | 'wiki' | 'mcmod' | 'web'
  sourceLabel: string
  url: string
  recommended?: boolean
  recipe?: TutorialRecipe
  recipes?: TutorialRecipe[]
}

export const tutorialCategoryOptions: Array<{ value: 'all' | TutorialCategory; label: string }> = [
  { value: 'all', label: '推荐' },
  { value: 'recipe', label: '合成' },
  { value: 'survival', label: '生存' },
  { value: 'build', label: '建造' },
  { value: 'farm', label: '农场' },
  { value: 'redstone', label: '红石' },
  { value: 'command', label: '命令' },
  { value: 'mod', label: '模组' },
  { value: 'bedrock', label: '基岩版' },
]

const CATEGORY_LABELS: Record<TutorialCategory, string> = {
  recipe: '合成',
  redstone: '红石',
  farm: '农场',
  survival: '生存',
  command: '命令',
  mod: '模组',
  build: '建造',
  bedrock: '基岩版',
}

function classifyTutorialTitle(title: string): TutorialCategory {
  const raw = title.replace(/^教程[\/／：:]?/, '')
  if (/红石|活塞|比较器|中继器|侦测器|电路|红石灯|发射器|漏斗|矿车|铁轨|音符盒|时钟/.test(raw)) return 'redstone'
  if (/农场|刷石|刷铁|刷怪|甘蔗|南瓜|西瓜|村民|繁殖|种植|养殖|作物|小麦|胡萝卜|马铃薯|仙人掌|竹子|蜂蜜|蜜蜂|钓鱼|岩浆|刷沙|凋灵|怪物/.test(raw)) return 'farm'
  if (/命令|指令|函数|记分板|NBT|数据包|选择器/.test(raw)) return 'command'
  if (/基岩版|基岩|手机版|携带版/.test(raw)) return 'bedrock'
  if (/模组|Mod|mod|MOD|Forge|Fabric|光影|材质|资源包|行为包|地图|服务器|联机|插件|开服|存档|封包|启动器/.test(raw)) return 'mod'
  if (/建筑|建造|房屋|别墅|城堡|桥|装饰|结构|树场|大树|雕像|像素画|道路|城市|园林|码头|村庄改造/.test(raw)) return 'build'
  return 'survival'
}

function displayWikiTitle(title: string): string {
  const stripped = title.replace(/^教程[\/／：:]\s*/, '').trim()
  return stripped || title
}

export const syncedWikiTutorials: TutorialEntry[] = (Array.isArray(wikiTutorialTitles) ? wikiTutorialTitles as string[] : [])
  .filter((title) => typeof title === 'string' && title.trim().length > 0 && title.trim() !== '教程')
  .map((title) => {
    const category = classifyTutorialTitle(title)
    return {
      id: `wiki-index:${title}`,
      title: displayWikiTitle(title),
      aliases: [title, displayWikiTitle(title)],
      category,
      categoryLabel: CATEGORY_LABELS[category],
      summary: 'Minecraft Wiki 教程页面，点击查看完整内容。',
      steps: [],
      source: 'wiki' as const,
      sourceLabel: 'Minecraft Wiki',
      url: wikiLink(title),
    }
  })

function wikiLink(title: string): string {
  return `https://wiki.biligame.com/mc/${encodeURIComponent(title.replace(/ /g, '_'))}`
}

function tutorial(
  id: string,
  title: string,
  category: TutorialCategory,
  summary: string,
  steps: string[],
  aliases: string[],
  options: { recommended?: boolean; url?: string } = {},
): TutorialEntry {
  return {
    id: `acl:${id}`,
    title,
    aliases,
    category,
    categoryLabel: CATEGORY_LABELS[category],
    summary,
    steps,
    source: 'acl',
    sourceLabel: 'ACL 百科',
    url: options.url ?? wikiLink(title),
    recommended: options.recommended,
  }
}

interface WikiRecipeRaw {
  id: string
  n: string
  r: Array<{
    t: string
    patternType: string
    grid?: string[]
    ingredients: Array<[string, number]>
    count?: number
    time?: number
    order?: string[]
  }>
}

function ingredientText(ingredients: Array<[string, number]>): string {
  return ingredients.map(([name, count]) => `${name} × ${count}`).join('、')
}

function gridRowText(grid: string[]): string {
  const rows: string[] = []
  for (let row = 0; row < 3; row += 1) {
    const cells = grid.slice(row * 3, row * 3 + 3)
    if (cells.some((cell) => Boolean(cell))) {
      rows.push(`第 ${row + 1} 行：${cells.map((cell) => cell || '空').join(' ｜ ')}`)
    }
  }
  return rows.join('；')
}

function buildRecipeTutorial(raw: WikiRecipeRaw, recipes: TutorialRecipe[]): TutorialEntry {
  const name = raw.n
  const primary = recipes[0]
  const summary = primary.kind === 'cooking'
    ? `${name}：把 ${primary.ingredients.map(([ingredient]) => ingredient).join('、')} 放进${primary.station}烧炼，完成后得到 ${primary.outputCount} 个。`
    : primary.kind === 'smithing'
      ? `${name}：在${primary.station}用 ${primary.ingredients.map(([ingredient]) => ingredient).join(' + ')} 升级获得。`
      : primary.kind === 'stonecutting'
        ? `${name}：在${primary.station}加工 ${primary.ingredients.map(([ingredient]) => ingredient).join('、')}，每次产出 ${primary.outputCount} 个。`
        : `${name}：${primary.kind === 'shapeless' ? '无序合成' : '在工作台按图摆放'}，需要 ${ingredientText(primary.ingredients)}，产出 ${primary.outputCount} 个。`
  const steps: string[] = []
  if (primary.kind === 'shaped' && primary.grid) {
    steps.push(`准备材料：${ingredientText(primary.ingredients)}。带有“任意”“或”“等”的材料可以用同类方块替换。`)
    steps.push(`打开${primary.station}，按 3×3 格子摆放：${gridRowText(primary.grid)}。`)
    steps.push(`从结果格取出 ${name}${primary.outputCount > 1 ? ` × ${primary.outputCount}` : ''}。`)
  } else if (primary.kind === 'shapeless') {
    steps.push(`准备材料：${ingredientText(primary.ingredients)}。`)
    steps.push(`打开${primary.station}，把这些材料放进任意格子，无序摆放也能合成。`)
    steps.push(`合成得到 ${name}${primary.outputCount > 1 ? ` × ${primary.outputCount}` : ''}。`)
  } else if (primary.kind === 'cooking') {
    steps.push(`准备材料：${ingredientText(primary.ingredients)}。`)
    const seconds = primary.time ? Math.max(1, Math.round(primary.time / 20)) : 10
    steps.push(`打开${primary.station}，把材料放进上方格子，下方放煤炭、木炭或其他燃料。`)
    steps.push(`等待约 ${seconds} 秒，烧炼完成后取出 ${name}${primary.outputCount > 1 ? ` × ${primary.outputCount}` : ''}。`)
  } else if (primary.kind === 'stonecutting') {
    steps.push(`准备材料：${ingredientText(primary.ingredients)}。`)
    steps.push(`打开切石机，放入材料并选择 ${name}，每次产出 ${primary.outputCount} 个。`)
  } else {
    const order = primary.order && primary.order.length > 0 ? primary.order : primary.ingredients.map(([ingredient]) => ingredient)
    steps.push(`准备材料：${order.join('、')}。`)
    steps.push(`打开锻造台，依次放入模板、要升级的装备和升级材料。`)
    steps.push(`确认后得到 ${name}${primary.outputCount > 1 ? ` × ${primary.outputCount}` : ''}。`)
  }
  if (recipes.length > 1) {
    const otherNames = recipes.slice(1).map((item) => `${item.station}（${ingredientText(item.ingredients)}）`).join('；')
    steps.push(`其他获取方式：${otherNames}。`)
  }
  return {
    id: `recipe:${raw.id}`,
    title: `${name}的合成与制作`,
    aliases: [name, `${name}配方`, `${name}合成`, `${name}怎么做`, `${name}制作`, `${name}合成表`, raw.id, raw.id.replace(/_/g, ' ')],
    category: 'recipe',
    categoryLabel: CATEGORY_LABELS.recipe,
    summary,
    steps,
    source: 'acl',
    sourceLabel: 'ACL 合成表',
    url: wikiLink(name),
    recipe: primary,
    recipes,
  }
}

const recipeRawRows = (Array.isArray(wikiRecipeRows) ? wikiRecipeRows : []) as unknown as WikiRecipeRaw[]

export const recipeTutorials: TutorialEntry[] = recipeRawRows
  .filter((raw) => raw && typeof raw.id === 'string' && typeof raw.n === 'string' && Array.isArray(raw.r) && raw.r.length > 0)
  .map((raw) => {
    const recipes: TutorialRecipe[] = raw.r.map((item) => ({
      station: item.t,
      kind: (item.patternType === 'shaped' || item.patternType === 'shapeless' || item.patternType === 'cooking' ||
        item.patternType === 'stonecutting' || item.patternType === 'smithing' ? item.patternType : 'shapeless') as TutorialRecipe['kind'],
      grid: item.grid,
      ingredients: item.ingredients,
      outputCount: item.count && item.count > 0 ? item.count : 1,
      time: item.time,
      order: item.order,
    }))
    return buildRecipeTutorial(raw, recipes)
  })

export const builtinTutorials: TutorialEntry[] = [
  tutorial(
    'stone-pickaxe',
    '石镐的制作与合成',
    'survival',
    '石镐用 3 个圆石和 2 根木棍合成，是前期挖铁矿石、煤矿和石头的关键工具。',
    [
      '准备材料：3 个圆石和 2 根木棍。圆石用木镐挖石头获得；木棍用 2 块木板上下合成，1 块木板能做出 4 根木棍。',
      '打开工作台，把 3 个圆石横着摆满最上面一排。',
      '把 2 根木棍竖着放在中间一列的下两格，也就是圆石中间那格的正下方两格。',
      '合成后把石镐放到快捷栏，用来挖石头、圆石、煤矿和铁矿石；挖黑曜石需要钻石镐。',
    ],
    ['石镐', '石稿', '石镐怎么做', '制作石镐', '合成石镐', '怎么样制作石镐', '怎么制作石镐', '如何制作石镐', '石镐合成表', 'stone pickaxe'],
    { recommended: true, url: wikiLink('镐') },
  ),
  tutorial(
    'pickaxe-tiers',
    '木镐、铁镐、钻石镐与下界合金镐',
    'survival',
    '不同材质的镐合成形状相同，只替换材料；能挖的方块和耐久随材质提升。',
    [
      '合成摆法都一样：最上面一排摆 3 个材料，中间一列下方竖放 2 根木棍。木镐用 3 块木板，石镐用 3 个圆石，铁镐用 3 个铁锭，金镐用 3 个金锭，钻石镐用 3 个钻石。',
      '挖掘等级：木镐和金镐可挖石头与煤矿，石镐可挖铁矿石，铁镐可挖钻石矿和金矿，钻石镐可挖黑曜石。',
      '下界合金镐由钻石镐加下界合金锭和锻造模板升级得到，保留原有附魔。',
      '木镐只适合前期过渡；附魔优先给铁镐或钻石镐，例如效率、耐久和经验修补。',
    ],
    ['木镐', '铁镐', '金镐', '钻石镐', '下界合金镐', '镐合成', '工具合成', '怎么制作木镐', '钻石镐怎么做', '铁镐怎么做'],
    { url: wikiLink('镐') },
  ),
  tutorial(
    'redstone-basics',
    '红石基础入门',
    'redstone',
    '从红石粉、信号强度到红石火把与拉杆，弄清红石电路为什么能工作。',
    [
      '红石粉最多传输 15 格信号，每经过一格强度减 1，用红石中继器可以重新增强到 15。',
      '红石火把默认点亮，被所在方块充能后熄灭；拉杆、按钮、压力板都能给相邻方块充能。',
      '先搭一个拉杆点亮红石灯的小电路，确认信号如何沿方块与红石粉传递。',
      '红石粉只连接相邻的电源与元件，交叉时不会自动连通，需要用中继器或方块隔离。',
    ],
    ['红石', '红石电路', '红石入门', 'redstone', '信号', '红石粉', '红石火把'],
    { recommended: true, url: wikiLink('红石电路') },
  ),
  tutorial(
    'redstone-repeater',
    '红石中继器与比较器',
    'redstone',
    '延迟调节、信号放大、单向传输、比较器大小比较与减法模式一次讲清。',
    [
      '中继器有 4 档延迟，每档 0.1 秒，右键可以调整；它只让信号单向通过，还能防止信号串线。',
      '比较器前端有火把为比较模式，输出两个输入的较大值；右键变成减法模式，输出差值。',
      '用比较器检测箱子、熔炉、漏斗和堆肥桶的储量，可以做满箱提醒与自动分类。',
      '信号强度不足或方向接反时比较器不会输出，先用红石火把把输入重新点亮。',
    ],
    ['中继器', '比较器', '红石延迟', '红石比较', 'repeater', 'comparator'],
    { recommended: true, url: wikiLink('红石中继器') },
  ),
  tutorial(
    'cobblestone-generator',
    '如何制作刷石机（圆石生成器）',
    'farm',
    '最经典的水与岩浆相遇成圆石的装置，几分钟就能搭好，还能扩展成全自动刷石机。',
    [
      '准备 5 个方块、1 桶水、1 桶岩浆和一根火把（或漏斗加箱子）。',
      '摆成 L 形槽：水源放在上方，让水向下流成瀑布；岩浆放在侧面，让岩浆流向水流边缘。',
      '水与岩浆接触的生成位置挖掉中间方块，留出圆石生成点，用镐在生成点采集。',
      '加装活塞与红石时钟可以自动推走圆石并送入漏斗；注意及时清理防止圆石顶掉活塞。',
      '基岩版同样适用，只需确认水的流向：水从高处落下时不会生成圆石。',
    ],
    ['刷石机', '圆石生成器', '如何制作刷石机', '怎么做刷石机', '无限圆石', 'cobblestone generator', '刷石'],
    { recommended: true, url: wikiLink('圆石') },
  ),
  tutorial(
    'fabric-mod-dev',
    '如何在 Minecraft 中制作模组（Fabric 篇）',
    'mod',
    '从零搭建 Fabric 模组开发环境，注册物品、方块与事件，最后打包成可安装的 jar。',
    [
      '安装 JDK 21 与 IntelliJ IDEA，下载 Fabric 官方模组模板生成器（fabricmc.net/develop/template）。',
      '把生成的项目导入 IDEA，等待 Gradle 同步完成，运行 runClient 验证开发环境。',
      '在 common 或主源码目录创建 Item/Block 类并注册，再到 assets/<modid> 下补语言文件与纹理。',
      '使用 Fabric API 的事件监听实现物品右键、方块交互等逻辑，客户端渲染内容放到 client 入口。',
      '执行 gradlew build 生成 build/libs 下的 jar，放进游戏 mods 目录并安装同版本 Fabric API。',
    ],
    ['模组制作', '制作模组', '如何在mc中制造模组', '开发模组', 'fabric模组', 'fabric开发', 'mod开发', '写mod', '制造模组'],
    { recommended: true, url: 'https://fabricmc.net/develop/' },
  ),
  tutorial(
    'neoforge-mod-dev',
    'NeoForge 模组开发入门',
    'mod',
    '面向 1.20.2 之后的 NeoForge 生态，搭建 MDK、注册内容并用数据生成简化资源。',
    [
      '安装 JDK 21，下载 NeoForge MDK 或使用 NeoForged 官方模板创建项目。',
      '导入 IDEA 并等待 Gradle 完成，执行 runClient 与 runData 检查开发环境。',
      '用 DeferredRegister 注册物品、方块、方块实体与创造模式标签页。',
      '通过事件总线监听玩家交互与方块放置，数据生成器生成模型、战利品表与配方。',
      '执行 gradlew build，把生成的 jar 安装到带有匹配 NeoForge 的版本中。',
    ],
    ['neoforge', 'neoforge模组', '制作mod', '模组开发', 'forge开发'],
    { url: 'https://neoforged.net/' },
  ),
  tutorial(
    'bedrock-addon',
    '基岩版附加包制作入门',
    'mod',
    '用行为包与资源包实现基岩版的物品、方块、实体与材质替换，并打包成 .mcaddon。',
    [
      '新建 behavior_pack 与 resource_pack 两个目录，分别写 manifest.json，UUID 必须唯一。',
      '行为包负责实体、方块、配方与战利品表；资源包负责纹理、模型、音效与语言文件。',
      '在 world_behavior_packs.json 与 world_resource_packs.json 中启用两个包，或直接导入游戏。',
      '把两个目录压缩成 zip，再把扩展名改为 .mcaddon 即可导入基岩版。',
    ],
    ['基岩版附加包', '行为包', '资源包', 'mcaddon', '基岩版模组', 'addon'],
    { url: wikiLink('附加包') },
  ),
  tutorial(
    'iron-farm',
    '刷铁机（铁傀儡农场）',
    'farm',
    '利用刷怪笼机制与村民恐慌生成铁傀儡，稳定获取铁锭与罂粟。',
    [
      '收集至少 3 个村民，准备床、工作台、铃铛与僵尸（用于惊吓村民）。',
      '在村民上方搭建平台与清水通道，让铁傀儡生成后落入收集区。',
      '用漏斗和箱子收集掉落物，岩浆或仙人掌处理铁傀儡掉落。',
      '确认村民能睡觉与工作，区块必须保持加载；基岩版生成条件与 Java 版不同。',
    ],
    ['刷铁机', '铁傀儡', '铁傀儡农场', 'iron farm', '刷铁'],
    { recommended: true, url: wikiLink('铁傀儡') },
  ),
  tutorial(
    'crop-farm',
    '全自动甘蔗、南瓜与西瓜农场',
    'farm',
    '用侦测器检测成熟、活塞收割、漏斗收集，一套电路就能挂机产出。',
    [
      '把作物种在水边一格，成熟后前方长出新方块；用侦测器朝向生长位置检测更新。',
      '侦测器信号启动活塞把甘蔗或南瓜推掉，让掉落物落进水道。',
      '水流把物品集中到漏斗与箱子；甘蔗可以直接在根部种植，南瓜与西瓜要留生长位。',
      '加大时钟周期或并联多组单元，避免活塞推坏耕地。',
    ],
    ['甘蔗农场', '南瓜农场', '西瓜农场', '自动农场', '全自动甘蔗机', 'automatic farm'],
    { url: wikiLink('甘蔗') },
  ),
  tutorial(
    'villager-trading',
    '村民交易大厅与繁殖',
    'survival',
    '用工作台刷新职业、讲台刷附魔书，再用打折和繁殖获得全套交易。',
    [
      '在村庄或自制繁殖机里繁殖村民，保证有床与食物。',
      '给村民安排工作台决定职业，不满意交易时拆掉工作台重新放置刷新。',
      '图书管理员用讲台刷新附魔书，目标是经验修补、耐久、效率与保护。',
      '治愈僵尸村民可获得永久大幅折扣，交易大厅用玻璃与栅栏隔离防止逃跑。',
    ],
    ['村民交易', '村民繁殖', '刷附魔书', '讲究师', '图书管理员', 'villager'],
    { url: wikiLink('村民') },
  ),
  tutorial(
    'enchanting',
    '附魔台与铁砧机制',
    'survival',
    '书架摆放、30 级附魔、铁砧合并与经验修补的处理方式。',
    [
      '附魔台周围摆 15 个书架，书架与附魔台之间留一格空气，最高可进行 30 级附魔。',
      '附魔有随机性，同一种附魔书可以反复刷新或直接用铁砧合并。',
      '铁砧合并会累积惩罚，先给物品附魔再合并更省经验；经验修补优先给镐与鞘翅。',
      '砂轮可以移除附魔并返还部分经验，但会清除所有附魔。',
    ],
    ['附魔', '附魔台', '铁砧', '经验修补', 'enchant', 'anvil'],
    { url: wikiLink('附魔') },
  ),
  tutorial(
    'brewing',
    '药水酿造与常用配方',
    'survival',
    '从地狱疣与基础药水开始，做治疗、力量、夜视、缓降与喷溅药水。',
    [
      '酿造台需要烈焰棒与圆石合成，燃料是烈焰粉，每个酿药周期 20 秒。',
      '地狱疣加水瓶得到粗制药水，再按配方加入糖、蜘蛛眼、烈焰粉等材料。',
      '红石延长持续时间，萤石粉增强效果；火药把药水变成喷溅型。',
      '常用：夜视+红石、力量+萤石、治疗喷溅、缓降+红石、水下呼吸。',
    ],
    ['药水', '酿造', '酿造台', '药水配方', 'potion', 'brewing'],
    { url: wikiLink('药水') },
  ),
  tutorial(
    'ender-dragon',
    '末影龙打法与末地攻略',
    'survival',
    '要塞定位、末影之眼、末地柱回血机制与无伤打法。',
    [
      '用末影之眼寻找要塞并激活末地传送门；末地传送门框架共 12 个，每个都放末影之眼。',
      '进入末地优先破坏末影水晶，可用弓、雪球或搭方块近战，注意床炸与水晶爆炸伤害。',
      '击杀末影龙后进入返回传送门，先驱者会生成末地折跃门，通往末地外岛与末地城。',
      '带好水桶、金苹果、附魔弓与方块，尽量从高处破坏水晶避免被击退。',
    ],
    ['末影龙', '末地', '末地传送门', '打龙', 'ender dragon', '末地攻略'],
    { recommended: true, url: wikiLink('末影龙') },
  ),
  tutorial(
    'nether-portal',
    '下界交通与快速旅行',
    'survival',
    '利用 1:8 坐标比例与冰道、鞘翅、下界门连接主世界家园。',
    [
      '主世界与下界坐标比为 1:8，每个下界方块相当于主世界 8 格。',
      '用黑曜石搭最小 4x5 传送门，用打火石点亮；连接两地的门都需建好。',
      '用蓝冰与船做高速冰道，或修复下界要塞周围通道避免迷路。',
      '重要地点用告示牌和不同颜色方块标记，避免下界门串门。',
    ],
    ['下界', '下界传送门', '快速旅行', '冰道', 'nether', '坐标比例'],
    { url: wikiLink('下界传送门') },
  ),
  tutorial(
    'slime-farm',
    '史莱姆农场与粘液球',
    'farm',
    '寻找史莱姆区块、搭建多层刷怪平台，稳定获得粘液球与粘液块。',
    [
      '在沼泽或地下 Y=40 以下的史莱姆区块建平台，区块会用工具或种子提前查询。',
      '平台每层间隔 3 格，铺满平整方块并插火把控制其他怪物生成。',
      '平台边缘用水流把史莱姆冲进收集通道，用漏斗与箱子收集粘液球。',
      '需要在玩家 24 格以外、128 格以内等待生成，挂机点选择很重要。',
    ],
    ['史莱姆', '史莱姆农场', '粘液球', '史莱姆区块', 'slime farm'],
    { url: wikiLink('史莱姆') },
  ),
  tutorial(
    'mob-farm',
    '刷怪塔与经验塔',
    'farm',
    '用水流与漏斗搭建通用刷怪塔，或改造刷怪笼做经验与掉落物农场。',
    [
      '刷怪塔需要黑暗环境与足够高度，让怪物掉落 22 格以上只剩一滴血。',
      '平台边缘用水流把怪物送入中间掉落井，底部用漏斗收集掉落物。',
      '经验塔可以用刷怪笼加水流与半砖控制生成位置，玩家站在下方挂机。',
      '注意游戏规则 doMobSpawning 与模拟距离设置，服务器可能限制刷怪。',
    ],
    ['刷怪塔', '经验塔', '刷怪笼', 'mob farm', '刷经验'],
    { url: wikiLink('刷怪塔') },
  ),
  tutorial(
    'autofurnace',
    '自动熔炉与自动分类',
    'redstone',
    '用漏斗、矿车与比较器做自动熔炉，再扩展成物品分类仓库。',
    [
      '熔炉上方漏斗进料、侧面漏斗取成品、下方漏斗取燃料，三个口分工明确。',
      '用比较器检测熔炉装满后启动漏斗锁，避免物品溢出。',
      '自动分类用漏斗与 41 个同类物品填满过滤槽，只让目标物品进入容器。',
      '分类系统逐格测试后再接入主仓库，避免串货导致整个分类失效。',
    ],
    ['自动熔炉', '自动分类', '分类系统', '漏斗', 'hopper', '自动仓库'],
    { url: wikiLink('漏斗') },
  ),
  tutorial(
    'command-block',
    '命令方块入门与常用指令',
    'command',
    '脉冲、循环与连锁命令方块的差别，以及传送、给予、时间和天气指令。',
    [
      '命令方块分脉冲、循环、连锁三种；循环方块持续执行，连锁方块由前一个方块触发。',
      '先启用作弊并输入 /give @s command_block 获取命令方块。',
      '常用指令：/tp 玩家 坐标、/time set day、/weather clear、/effect give @s speed 60 1。',
      '用红石时钟或拉杆触发，调试时在聊天栏先验证命令语法。',
    ],
    ['命令方块', '指令', 'command block', 'tp指令', '常用指令'],
    { recommended: true, url: wikiLink('命令方块') },
  ),
  tutorial(
    'execute-command',
    'execute 指令与选择器',
    'command',
    '理解 @p、@a、@s 选择器与 execute as/at/positioned 的组合。',
    [
      '@p 最近玩家，@a 所有玩家，@s 自己，@e 所有实体，@r 随机玩家。',
      'execute as @a at @s run ... 表示在每个玩家所在位置以其身份执行命令。',
      'if block、if entity、unless score 可用于条件判断，做小游戏与自动系统。',
      '复杂命令拆成多个命令方块逐段测试，避免一条指令过长出错。',
    ],
    ['execute', '选择器', '指令选择器', 'minecraft execute', '命令'],
    { url: wikiLink('命令') },
  ),
  tutorial(
    'datapack',
    '数据包开发入门',
    'command',
    '不装模组也能用数据包添加配方、战利品表、进度与函数。',
    [
      '建立 pack.mcmeta 与 data/<命名空间>/ 目录结构，pack_format 对应游戏版本。',
      'functions 放 .mcfunction，recipes 放 JSON 配方，loot_tables 放战利品表。',
      '用 /reload 重载数据包，函数可通过 /function 命名空间:函数名 调用。',
      '把数据包放进存档的 datapacks 目录即可在单人世界生效。',
    ],
    ['数据包', 'datapack', 'mcfunction', '函数', 'pack.mcmeta'],
    { url: wikiLink('数据包') },
  ),
  tutorial(
    'piston-door',
    '活塞门与红石机械',
    'redstone',
    '用粘性活塞、侦测器、红石中继器和方块更新做出自动门与隐藏门。',
    [
      '粘性活塞最多推动 12 个方块，带方块的粘性活塞可以拉动一个方块。',
      '隐藏门常用 2x2 活塞门：用红石火把反转信号让门保持关闭，按钮触发后打开。',
      '侦测器能检测方块更新，适合做自动门与 BUD 机械。',
      '先用创造模式测试，再确认门关闭后没有暴露活塞与红石线路。',
    ],
    ['活塞门', '红石门', '自动门', '隐藏门', '活塞', 'piston'],
    { url: wikiLink('活塞') },
  ),
  tutorial(
    'redstone-clock',
    '红石时钟与高频电路',
    'redstone',
    '用中继器、比较器、侦测器与红石火把做出不同周期的时钟信号。',
    [
      '中继器自环可以做成周期 1 到 4 档的简单时钟，调档改变频率。',
      '比较器减法和红石火把可以形成更短周期的高频脉冲。',
      '高频电路容易造成卡顿与活塞烧毁，优先用低频率并加开关控制。',
      '先单独测试时钟输出再接负载，避免影响其他机器。',
    ],
    ['红石时钟', '高频红石', '时钟电路', 'redstone clock', '脉冲'],
    { url: wikiLink('红石电路') },
  ),
  tutorial(
    'redstone-lift',
    '红石电梯与全自动种植',
    'redstone',
    '用粘液块、活塞与红石中继器搭建可上下楼的红石电梯。',
    [
      '建造两列粘液块柱并留出活塞推拉空间，上下各用一个活塞控制升降。',
      '用中继器控制脉冲顺序，确保先推再拉，避免粘液块卡住玩家。',
      '乘坐时站在粘液块上方，楼层用半砖或栅栏限位。',
      '电梯需要足够高度和天花板空间，先在创造模式验证再搬到生存。',
    ],
    ['红石电梯', '电梯', '粘液块', 'redstone elevator'],
    { url: wikiLink('红石电路') },
  ),
  tutorial(
    'first-days',
    '生存第一天开局流程',
    'survival',
    '出生点找树、快速造工作台与石制工具，再建安全屋和床。',
    [
      '先砍树做工作台与木镐，挖石头升级到石剑、石镐与石斧。',
      '趁天黑前采集食物与羊毛，做床跳过夜晚，避免被怪物围攻。',
      '用圆石围出简单安全屋并插火把，标记出生点与矿洞入口。',
      '准备水桶与盾牌，探索前把贵重物品放进箱子。',
    ],
    ['新手', '生存第一天', '开局', '怎么玩', '新手教程', 'first day'],
    { recommended: true, url: wikiLink('教程/第一天') },
  ),
  tutorial(
    'diamond-mining',
    '钻石矿层与挖矿方法',
    'survival',
    '钻石最佳高度、鱼骨挖矿与安全注意事项。',
    [
      'Java 版钻石在 Y=-64 到 16 之间，Y=-59 附近最容易找到深板岩层钻石。',
      '用铁镐以上工具挖钻石，带水桶应对熔岩，随身带火把与方块。',
      '鱼骨挖矿在主通道两侧每隔 2 格挖支道，提高覆盖面积。',
      '遇到岩浆用方块封住，看到钻石先清理周围再挖，避免掉进岩浆。',
    ],
    ['钻石', '挖矿', '钻石矿层', '鱼骨挖矿', 'diamond', '矿洞'],
    { url: wikiLink('钻石矿') },
  ),
  tutorial(
    'elytra',
    '鞘翅与烟花火箭',
    'survival',
    '末地船获取鞘翅、烟花火箭合成与飞行技巧。',
    [
      '在末地外岛找到末地船，里面的物品展示框中有鞘翅。',
      '合成烟花火箭需要纸与火药，飞行时用烟花推进，时间越久的烟花推进越久。',
      '起飞时站在高处跳起展开鞘翅，下落中再展开更安全。',
      '带经验修补与耐久附魔，飞行时注意撞击伤害。',
    ],
    ['鞘翅', '烟花', '烟花火箭', 'elytra', '飞行', '末地船'],
    { url: wikiLink('鞘翅') },
  ),
  tutorial(
    'beacon',
    '信标与信标金字塔',
    'survival',
    '信标激活条件、矿物方块底座与增益效果选择。',
    [
      '信标底座需要铁块、金块、钻石块、绿宝石块或下界合金块，最高 4 层。',
      '信标范围随层数增加，激活后右键选择速度、急迫、抗性提升等效果。',
      '先做 3x3 铁块底座即可激活 1 层信标，信标上方留空气。',
      '选择效果前确认要长期使用的增益，更换会消耗矿物。',
    ],
    ['信标', 'beacon', '信标金字塔', '增益效果'],
    { url: wikiLink('信标') },
  ),
  tutorial(
    'bedrock-redstone',
    '基岩版红石差异',
    'bedrock',
    '基岩版红石与 Java 版在活塞、准连接、侦测器和卡顿上的常见差异。',
    [
      '基岩版没有 Java 版同样的准连接，部分 BUD 机械在基岩版不会生效。',
      '基岩版活塞推出方块的顺序与移动方块行为不同，红石机器要按基岩版教程搭。',
      '基岩版可以移动容器与部分方块实体，但不同版本可能随时改动。',
      '跨版本机器先确认版本号，尽量选择不依赖版本特性的稳定结构。',
    ],
    ['基岩版红石', 'be红石', '基岩版', 'bedrock redstone', '基岩版差别'],
    { url: wikiLink('红石电路') },
  ),
  tutorial(
    'bedrock-cape',
    '基岩版披风与皮肤管理',
    'bedrock',
    '基岩版皮肤包格式、披风显示条件与皮肤库导入方式。',
    [
      '基岩版皮肤使用 .mcskin 或直接导入 64x64 PNG 皮肤文件。',
      '披风显示需要正版账号或皮肤包中的披风定义，离线皮肤不会显示披风。',
      '在 ACL 皮肤库中可以直接选择基岩版资源包目录打开本地皮肤包。',
      '替换皮肤后重新进入游戏或切换角色即可生效。',
    ],
    ['基岩版披风', '基岩皮肤', '皮肤包', 'bedrock skin'],
    { url: wikiLink('皮肤') },
  ),
  tutorial(
    'modern-house',
    '现代风格房屋建造',
    'build',
    '从地基、配色到屋顶与内饰的现代房屋思路，适合生存建造。',
    [
      '先确定 9x9 或 11x11 地基，用白色混凝土与深色木材做对比。',
      '大窗户用玻璃或染色玻璃，框架用去皮原木与石砖。',
      '屋顶平顶加挑檐，入口用楼梯与台阶做台阶式过渡。',
      '内部用木质家具与灯笼照明，避免火把直接插在墙面上。',
    ],
    ['建筑', '现代房屋', '房子', '建造', '现代建筑', 'house'],
    { url: wikiLink('教程/建造房屋') },
  ),
  tutorial(
    'build-roof-stairs',
    '屋顶、楼梯与台阶建造技巧',
    'build',
    '用楼梯和台阶做坡屋顶、檐口与窗框，让房子不再像方盒子。',
    [
      '先搭好墙体与屋檐位置，屋顶向两侧各挑出 1 格，避免雨滴落在墙面上；木屋用深色原木做屋脊。',
      '坡屋顶用楼梯方块铺斜面，内侧补满台阶或完整方块，防止从屋里看到缝隙和火把光。',
      '窗户用玻璃板而不是玻璃块，四周用楼梯做窗框；每层窗台放活板门或台阶当装饰。',
      '最后用灯笼、花盆、栅栏和树叶做外立面点缀，保持配色不超过 3 种主色。',
    ],
    ['屋顶', '楼梯', '台阶', '房屋建造', '建筑技巧', '屋檐', '房子设计'],
    { url: wikiLink('教程/建造房屋') },
  ),
  tutorial(
    'build-material-palette',
    '建筑配色与材质搭配',
    'build',
    '选对主色、辅助色和点缀色，让建筑看起来更自然。',
    [
      '先定主色：石材、木材或陶瓦选一种占 60% 左右；辅助色用深浅不同的同类材质；点缀色只用少量亮色。',
      '石砖搭配深色原木、白色混凝土搭配深色木板都是新手不容易出错的组合。',
      '墙面不要大面积纯平，适当加入凹凸：柱子、窗框、花坛和雨棚都能打破平面。',
      '生存模式先用泥土和圆石打草稿，确认比例后再换正式材质。',
    ],
    ['建筑配色', '材质搭配', '建筑材料', '装饰方块', '建筑教程'],
    { url: wikiLink('教程/建造房屋') },
  ),
  tutorial(
    'build-village-road',
    '村庄改造与道路规划',
    'build',
    '从道路、路灯和农田入手改造村庄，比推倒重建更省材料。',
    [
      '先观察村庄原有房屋朝向，用草径、石砖和砂砾把主要道路连通，路宽保持 2 至 3 格。',
      '每隔 8 至 10 格放一盏路灯：栅栏加灯笼，或者石墙加荧石，注意照明防止刷怪。',
      '把农田用栅栏和活板门围起来，补上堆肥桶、水井和集市摊位，保留村民原有工作站点。',
      '最后统一屋顶材质与外墙颜色，村庄整体风格会立刻整齐很多。',
    ],
    ['村庄改造', '道路', '路灯', '村庄建设', '建筑规划'],
    { url: wikiLink('村庄') },
  ),
  tutorial(
    'redstone-fake',
    '红石误区与排错清单',
    'redstone',
    '信号不亮、机器串线、活塞不动作时的快速排查步骤。',
    [
      '先检查电源方向与信号强度，红石粉是否被方块隔断。',
      '中继器方向是否接反，比较器模式与朝向是否正确。',
      '活塞前方是否被阻挡，粘性活塞是否拉到了不可移动方块。',
      '单机用 F3 查看区块与红石更新，服务器检查插件限制与模拟距离。',
    ],
    ['红石排错', '红石不亮', '红石教程', '电路故障'],
    { url: wikiLink('红石电路') },
  ),
  tutorial(
    'acl-terracotta-lobby',
    'ACL 联机大厅与陶瓦联机',
    'mod',
    'ACL 使用陶瓦（Terracotta）做 P2P 内网穿透联机，不需要自己安装服务端，也不用改路由器端口映射。',
    [
      '进入联机选项后先同意联机协议，再打开联机大厅；公开房间直接点卡片或右下角“加入”。',
      '第一次创建或加入房间时，ACL 会把陶瓦联机组件下载到 ACL/runtimes/terracotta，并显示下载进度和速度；以后直接复用，不再重复下载。',
      '创建 Java 房间：选择版本并创建后，ACL 会自动启动游戏与陶瓦扫描。进入存档后按 Esc 选择“对局域网开放”，陶瓦检测到局域网世界后自动生成房间码。',
      '把房间码发给好友，好友在加入框粘贴房间码即可；同一个世界只需房主开放一次局域网。',
      '联机走点对点内网穿透，房主需要保持游戏和启动器运行；如果双方都在严格 NAT 或对称 NAT 下，自动选择公共中继节点，速度会受中继影响。',
    ],
    ['陶瓦', '陶瓦联机', 'ACL 联机', '联机大厅', '内网穿透', 'P2P 联机', '创建房间', '加入房间', '房间码', '局域网联机', 'terracotta'],
    { recommended: true, url: wikiLink('教程/联机') },
  ),
  tutorial(
    'acl-bedrock-download',
    'ACL 基岩版下载与安装说明',
    'bedrock',
    '基岩版版本目录现在无需登录微软正版账号即可选择并下载安装包；下载完成后由 ACL 调用官方运行时进行解包与启动。',
    [
      '在下载页切到基岩版，进入版本目录选择正式版或预览版。',
      '没有登录微软账号也可以点击下载，安装进度会在右下角悬浮窗和基岩安装面板里显示。',
      '下载完成后 ACL 会校验文件并解包注册；如果注册失效，可在工具检测或重新启动时自动修复。',
      '启动基岩版游戏仍按官方要求使用微软账号同步授权；离线浏览和下载不需要登录。',
    ],
    ['基岩下载', '基岩安装', '基岩版下载', '无需登录', 'bedrock download', 'pc基岩版'],
    { url: wikiLink('基岩版') },
  ),
  tutorial(
    'acl-my-resources-import',
    'ACL 我的资源导入模组与光影',
    'mod',
    '不用去资源中心也能把本地已有的模组、光影、材质包导入“我的资源”。',
    [
      '先安装并选中一个 Java 版本，打开下载页 → 我的资源。',
      '点击“导入资源”，选择本地文件：.jar 会放进 mods；含 shaders/ 目录的 .zip 会放进 shaderpacks；其余包含 assets/ 或 pack.mcmeta 的 .zip 会放进 resourcepacks。',
      '光影需要先用 Iris 或 OptiFine 启动版本；导入后在“我的资源”的对应分类里确认已安装。',
      '基岩版“我的资源”同样可以导入本地 .mcpack/.mcaddon 附加包，导入后进入游戏资源包或行为包界面启用。',
    ],
    ['导入模组', '导入光影', '本地模组', '我的资源', '导入资源', '资源库', '导入材质包'],
    { url: wikiLink('模组') },
  ),
  tutorial(
    'acl-account-login',
    'ACL 微软账号设备码登录',
    'mod',
    'ACL 使用微软官方设备码登录，无需在启动器里输入密码。',
    [
      '在账户或启动页左上角点击微软登录，弹窗会显示一次性代码并自动复制。',
      '浏览器会打开 microsoft.com/link，把代码粘贴进去并登录微软账号；如果浏览器没打开，可点弹窗里的“打开浏览器”。',
      '在微软官方页面确认授权并看到“大功告成”后，回到 ACL，登录会自动完成。',
      '离线账号与微软账号在左上角“微软 / 离线”切换；离线用户名支持中文、字母、数字和下划线，3 至 16 位。',
    ],
    ['微软登录', '设备码', '登录账号', '离线账号', '微软账号', '登录失败'],
    { url: wikiLink('教程/登录') },
  ),
  tutorial(
    'bedrock-skin-cape-sync',
    '基岩与 Java 皮肤、披风互通规则',
    'bedrock',
    'ACL 会把当前皮肤同步成基岩本地皮肤包，但正版账号披风和角色创建器 3D 装饰不会跨版本自动带过去。',
    [
      '在皮肤库“我的”中选中的皮肤（包括从微软正版获取并上传的皮肤）会写入基岩开发皮肤包，进入基岩更衣室的经典皮肤里选择 ACL Local Skin 即可本地显示；服务器若开启“只允许受信任皮肤”，其他玩家看不到自定义皮肤。',
      '披风库的微软披风分“Java 披风”和“基岩披风”子选项卡：Java 披风来自 Java 正版账号，不会自动带到基岩；基岩商城披风与角色创建器 3D 装饰只属于基岩，也不会显示到 Java。',
      '自定义披风可以导入并随本地皮肤包写入披风字段，部分基岩版本或服务器可能不显示，不能替代基岩商城披风。',
    ],
    ['基岩皮肤', '皮肤互通', '披风', '微软披风', '基岩披风', '基岩商城', '3D装饰', 'cape'],
    { url: wikiLink('皮肤') },
  ),
  tutorial(
    'lan-world-open',
    '如何对局域网开放世界',
    'mod',
    'Java 版单人存档可以临时对局域网开放，让同一网络或联机组件里的好友加入。',
    [
      '进入要分享的存档，按 Esc 打开游戏菜单，点击“对局域网开放”。',
      '可以设置临时游戏模式和是否允许作弊，点击“创造一个局域网世界”。',
      '聊天栏出现“本地游戏已在端口 xxxxx 上开启”就表示成功；不要关闭这个存档。',
      '使用 ACL 创建房间时，保持游戏窗口运行，等待联机组件扫描到端口即可生成房间码。',
    ],
    ['对局域网开放', '局域网', '局域网世界', 'LAN', '开放局域网', '联机端口', '开服'],
    { url: wikiLink('教程/局域网') },
  ),
  tutorial(
    'villager-trading',
    '村民繁殖与交易打折',
    'farm',
    '搭建村民繁殖机、控制职业与刷附魔书的基础思路。',
    [
      '用床、工作站点和足够的食物（面包、胡萝卜、马铃薯、甜菜根）让村民繁殖；至少留出两张床和多余床位。',
      '把无业村民放在讲台旁变图书管理员，反复刷新附魔书；用僵尸吓一次村民再治疗可获得交易折扣。',
      '用床和钟控制繁殖中心，再把村民分流到各个交易站，避免所有村民乱跑。',
      '基岩版和 Java 版村民繁殖判定略有差异，跨版本照抄前先核对版本。',
    ],
    ['村民繁殖', '村民打折', '图书管理员', '附魔书', '交易', 'villager', '刷村民'],
    { url: wikiLink('村民') },
  ),
  tutorial(
    'iron-farm-basic',
    '简易刷铁机原理',
    'farm',
    '利用村民受惊生成铁傀儡，再用岩浆或漏斗收集铁锭。',
    [
      '至少准备 3 个村民、床和工作站，让它们处于“睡觉—被僵尸恐吓”的循环。',
      '把僵尸藏在村民看不到但距离足够近的位置，铁傀儡会不断在村民周围生成。',
      '用漏斗和箱子收集掉落物，用岩浆烧掉不需要的掉落物前先做好分类。',
      '基岩版刷铁机与 Java 版生成规则不同，请使用对应版本的教程结构。',
    ],
    ['刷铁机', '铁傀儡农场', '铁锭农场', 'iron farm', '刷铁'],
    { url: wikiLink('铁傀儡') },
  ),
  tutorial(
    'nether-alloy',
    '下界合金装备升级',
    'survival',
    '下界合金是当前版本的顶级装备材料，需要用升级模板在下界锻造。',
    [
      '先挖远古残骸：在下界 Y=15 附近用床或 TNT 炸矿效率最高，注意防爆与防火。',
      '把远古残骸烧成下界合金碎片，再与金锭合成下界合金锭。',
      '在堡垒遗迹或猪灵堡垒找到下界合金升级锻造模板，并复制模板；找锻造台用钻石装备加下界合金锭升级。',
      '升级后保留原附魔；先用铁砧把附魔打满再升级更省经验。',
    ],
    ['下界合金', '远古残骸', '下界合金锭', '锻造模板', 'netherite'],
    { url: wikiLink('下界合金') },
  ),
  tutorial(
    'elytra-flying',
    '鞘翅获取与烟花飞行',
    'survival',
    '击败末影龙后到末地船拿鞘翅，配合烟花火箭长距离飞行。',
    [
      '击败末影龙后穿过末地折跃门进入末地外岛，找到末地船，船头箱子里有鞘翅。',
      '把鞘翅装备到胸甲槽，从高处跳下后按空格展开滑翔；用烟花火箭加速。',
      '注意烟花火箭用火药和纸合成，不要用带爆炸效果的烟花火箭当推进剂。',
      '落地前留足高度或提前收翅膀，避免摔伤。',
    ],
    ['鞘翅', '烟花火箭', '末地船', '飞行', 'elytra', '滑翔'],
    { url: wikiLink('鞘翅') },
  ),
  tutorial(
    'chunk-slime-farm',
    '史莱姆区块与粘液球农场',
    'farm',
    '找到史莱姆区块，做多层刷怪平台收集粘液球。',
    [
      '用种子查询工具或游戏内地图找到附近史莱姆区块，史莱姆只在 Y=40 以下的特定区块生成。',
      '挖出多层平台，平台间留 2 格高度，底下用漏斗和箱子收集粘液球。',
      '在平台边缘放栅栏门或挖沟，减少史莱姆堆积导致的卡顿。',
      '多人服务器可能禁刷怪塔，先确认服务器规则。',
    ],
    ['史莱姆农场', '史莱姆区块', '粘液球', 'slime farm', '刷粘液'],
    { url: wikiLink('史莱姆') },
  ),
  tutorial(
    'backup-world',
    '存档备份与恢复',
    'survival',
    '升级版本或装模组前先备份存档，出错时可快速回退。',
    [
      '单人存档位于 .minecraft/saves 下，每个世界是一个文件夹；启动器隔离版本时位于对应版本目录的 saves。',
      '退出游戏后再复制 saves 文件夹到其他磁盘，不要游戏运行中直接打包整个世界。',
      'ACL 的版本管理与工具检测支持存档备份，也可以手动复制到备份文件夹。',
      '恢复时先删掉损坏的存档文件夹，再把备份放回 saves 并重命名。',
    ],
    ['存档备份', '备份存档', '存档恢复', 'saves', '存档损坏'],
    { url: wikiLink('教程/存档') },
  ),
]

const SEARCH_SYNONYMS: Record<string, string> = {
  redstone: '红石',
  mod: '模组',
  mods: '模组',
  cobblestone: '圆石',
  generator: '生成器',
  farm: '农场',
  elytra: '鞘翅',
  beacon: '信标',
  dragon: '末影龙',
  villager: '村民',
  enchant: '附魔',
  potion: '药水',
  piston: '活塞',
  hopper: '漏斗',
  command: '命令',
  datapack: '数据包',
  addon: '附加包',
  bedrock: '基岩版',
  wiki: '百科',
}

const SEARCH_STOP_WORDS = [
  '怎么样',
  '怎样制作',
  '怎么制作',
  '如何制作',
  '怎样才能',
  '怎么才能',
  '咋样',
  '如何在',
  '我的世界中',
  '我的世界',
  '在mc中',
  '在mc',
  '怎么',
  '如何',
  '怎样',
  '制作',
  '制造',
  '合成',
  '合成表',
  '配方',
  '获得',
  '获取',
  '造一个',
  '做一个',
  '搭建',
  '教程',
  '攻略',
  '方法',
  '步骤',
  '大全',
  'minecraft',
  'mc',
  '的',
  '吗',
  '呢',
  '啊',
  '？',
  '?',
  '。',
  '，',
  ',',
]

export function normalizeTutorialQuery(query: string): string {
  let value = query.trim().toLowerCase()
  for (const [english, chinese] of Object.entries(SEARCH_SYNONYMS)) {
    value = value.replace(new RegExp(`\\b${english}\\b`, 'g'), chinese)
  }
  value = value.replace(/[^\u4e00-\u9fa5a-z0-9]+/g, '')
  return value
}

export function simplifyTutorialQuery(query: string): string {
  let value = query.trim().toLowerCase().replace(/\s+/g, '')
  const stopWords = [...SEARCH_STOP_WORDS].sort((left, right) => right.length - left.length)
  for (const word of stopWords) {
    value = value.split(word).join('')
  }
  value = value.replace(/[^\u4e00-\u9fa5a-z0-9]+/g, '')
  return value || normalizeTutorialQuery(query)
}

function queryTokens(value: string): string[] {
  const tokens = new Set<string>()
  if (!value) return []
  if (value.length <= 4) tokens.add(value)
  const ascii = value.match(/[a-z0-9]{2,}/g) ?? []
  for (const word of ascii) tokens.add(word)
  const chinese = value.replace(/[a-z0-9]+/g, '')
  for (let size = 2; size <= 4; size += 1) {
    for (let index = 0; index + size <= chinese.length; index += 1) {
      tokens.add(chinese.slice(index, index + size))
    }
  }
  if (tokens.size === 0) tokens.add(value)
  return Array.from(tokens)
}

function scoreTutorial(entry: TutorialEntry, query: string, simplified: string): number {
  if (!query) return 0
  const title = entry.title.toLowerCase().replace(/\s+/g, '')
  const aliases = entry.aliases.map((alias) => alias.toLowerCase().replace(/\s+/g, ''))
  const tags = `${title}${aliases.join('')}`
  const summary = entry.summary.toLowerCase()
  const steps = entry.steps.join(' ').toLowerCase()
  let score = 0
  if (title === query || title === simplified) score += 220
  if (title.includes(query)) score += 160
  if (simplified && title.includes(simplified)) score += 140
  if (query.length >= 2 && simplified.length >= 2 && (query.includes(title) || simplified.includes(title))) score += 90
  for (const alias of aliases) {
    if (alias === query || alias === simplified) score += 150
    else if (alias.includes(query) || (simplified && alias.includes(simplified))) score += 95
  }
  for (const token of queryTokens(simplified || query)) {
    if (token.length < 2 && !/[a-z0-9]/.test(token)) continue
    if (title.includes(token)) score += 28
    if (tags.includes(token)) score += 16
    if (summary.includes(token)) score += 5
    if (steps.includes(token)) score += 2
  }
  if (score < 40) {
    score += fuzzyChineseScore(title, aliases, simplified || query)
  }
  return score
}

const pinyinCache = new Map<string, string>()

function toPinyin(value: string): string {
  const key = value.trim()
  if (!key) return ''
  const hit = pinyinCache.get(key)
  if (hit !== undefined) return hit
  let out = ''
  try {
    const parts = pinyin(key, { toneType: 'none', type: 'array', nonZh: 'consecutive' }) as string[]
    out = parts.join('').toLowerCase().replace(/[^a-z0-9]+/g, '')
  } catch {
    out = ''
  }
  if (pinyinCache.size > 4000) pinyinCache.clear()
  pinyinCache.set(key, out)
  return out
}

function levenshteinWithin(a: string, b: string, limit: number): number {
  if (a === b) return 0
  if (Math.abs(a.length - b.length) > limit) return limit + 1
  let prev = Array.from({ length: b.length + 1 }, (_, i) => i)
  for (let i = 1; i <= a.length; i += 1) {
    const cur = [i]
    let rowMin = i
    for (let j = 1; j <= b.length; j += 1) {
      const cost = a[i - 1] === b[j - 1] ? 0 : 1
      const value = Math.min(prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost)
      cur.push(value)
      if (value < rowMin) rowMin = value
    }
    if (rowMin > limit) return limit + 1
    prev = cur
  }
  return prev[b.length]
}

function bestWindowDistance(needle: string, haystack: string, limit: number): number {
  if (!needle || !haystack) return limit + 1
  if (haystack.includes(needle)) return 0
  const size = needle.length
  if (haystack.length < size) return levenshteinWithin(needle, haystack, limit)
  let best = limit + 1
  for (let index = 0; index <= haystack.length - size; index += 1) {
    const dist = levenshteinWithin(needle, haystack.slice(index, index + size), limit)
    if (dist < best) {
      best = dist
      if (best === 1) break
    }
  }
  return best
}

function fuzzyChineseScore(title: string, aliases: string[], query: string): number {
  const cleaned = query.replace(/[^\u4e00-\u9fa5a-z0-9]+/g, '')
  if (!cleaned) return 0
  const chineseQuery = cleaned.replace(/[a-z0-9]+/g, '')
  const queryPy = toPinyin(cleaned)
  if (!queryPy || queryPy.length < 3) return 0
  const targets = [title, ...aliases].filter(Boolean)
  let best = 0
  const pyLimit = queryPy.length >= 7 ? 2 : 1
  for (const target of targets) {
    if (best >= 110) break
    const py = toPinyin(target)
    if (!py) continue
    if (py === queryPy) {
      best = Math.max(best, 120)
      continue
    }
    if (py.includes(queryPy)) {
      best = Math.max(best, 105)
      continue
    }
    if (chineseQuery.length >= 2) {
      const targetDist = bestWindowDistance(chineseQuery, target, 1)
      if (targetDist <= 1) best = Math.max(best, 92 - targetDist * 24)
    }
    const pyDist = bestWindowDistance(queryPy, py, pyLimit)
    if (pyDist <= pyLimit) best = Math.max(best, 86 - pyDist * 20)
  }
  return best
}

export function searchBuiltinTutorials(query: string, category: 'all' | TutorialCategory = 'all'): TutorialEntry[] {
  const normalized = normalizeTutorialQuery(query)
  const simplified = simplifyTutorialQuery(query)
  const builtinPool = category === 'all' ? builtinTutorials : builtinTutorials.filter((entry) => entry.category === category)
  const wikiPool = category === 'all'
    ? syncedWikiTutorials
    : syncedWikiTutorials.filter((entry) => entry.category === category)
  const recipePool = category === 'all' || category === 'recipe' ? recipeTutorials : []
  if (!normalized) {
    if (category === 'recipe') return recipeTutorials
    if (category === 'all') {
      return [...builtinPool].sort((left, right) => Number(Boolean(right.recommended)) - Number(Boolean(left.recommended)))
    }
    return [...builtinPool, ...wikiPool].sort((left, right) => Number(Boolean(right.recommended)) - Number(Boolean(left.recommended)))
  }
  const scored = [...builtinPool, ...wikiPool, ...recipePool]
    .map((entry) => ({ entry, score: scoreTutorial(entry, normalized, simplified) }))
    .filter((item) => item.score > 0)
    .sort((left, right) => right.score - left.score)
  const topScore = scored[0]?.score ?? 0
  const minScore = topScore >= 120 ? Math.max(30, Math.floor(topScore * 0.18)) : 1
  const filtered = scored.filter((item) => item.score >= minScore)
  const seen = new Set<string>()
  const output: TutorialEntry[] = []
  for (const item of filtered) {
    if (seen.has(item.entry.title)) continue
    seen.add(item.entry.title)
    output.push(item.entry)
    if (output.length >= 80) break
  }
  return output
}

function stripHtml(value: string): string {
  return value
    .replace(/<[^>]+>/g, '')
    .replace(/&nbsp;/g, ' ')
    .replace(/&amp;/g, '&')
    .replace(/&lt;/g, '<')
    .replace(/&gt;/g, '>')
    .replace(/&quot;/g, '"')
    .replace(/&#39;/g, "'")
    .replace(/\s+/g, ' ')
    .trim()
}

interface WikiSearchRow {
  title?: string
  snippet?: string
  timestamp?: string
}

async function fetchWikiSearchPage(term: string, offset: number, limit: number): Promise<{ rows: WikiSearchRow[]; total: number }> {
  const url = `https://wiki.biligame.com/mc/api.php?action=query&list=search&srsearch=${encodeURIComponent(term)}&format=json&utf8=1&srlimit=${limit}&sroffset=${offset}&srprop=snippet`
  const text = await fetchRemoteText(url)
  const parsed = JSON.parse(text.body) as {
    query?: { search?: WikiSearchRow[]; searchinfo?: { totalhits?: number } }
  }
  return {
    rows: parsed.query?.search ?? [],
    total: Number(parsed.query?.searchinfo?.totalhits ?? 0),
  }
}

const QUERY_GENERIC_TOKENS = new Set([
  '我的',
  '世界',
  '我的世界',
  '怎么',
  '如何',
  '怎样',
  '什么',
  '可以',
  '一个',
  '这个',
  '那个',
  '教程',
  '攻略',
  '方法',
  '步骤',
  '大全',
  '制作',
  '合成',
  '获得',
  '获取',
  'mc',
  'minecraft',
])

const QUERY_ACTION_SUFFIXES = ['怎么打', '怎么做', '怎么弄', '怎么用', '如何打', '如何做', '如何弄', '如何用', '教程', '攻略', '方法', '步骤', '大全', '吗', '呢', '啊', '打', '做', '弄', '建', '造', '用']
const QUERY_ACTION_PREFIXES = ['怎么样', '怎样制作', '怎么制作', '如何制作', '怎么才能', '怎样才能', '怎么用', '如何用', '怎么', '如何', '怎样', '请问', '求', '用']

function trimQueryActions(value: string): string {
  let text = value.trim()
  let changed = true
  while (changed && text.length > 2) {
    changed = false
    for (const prefix of QUERY_ACTION_PREFIXES) {
      if (text.startsWith(prefix) && text.length - prefix.length >= 2) {
        text = text.slice(prefix.length)
        changed = true
        break
      }
    }
    for (const suffix of QUERY_ACTION_SUFFIXES) {
      if (text.endsWith(suffix) && text.length - suffix.length >= 2) {
        text = text.slice(0, -suffix.length)
        changed = true
        break
      }
    }
  }
  return text.replace(/[^\u4e00-\u9fa5a-z0-9]+/g, '') || value
}

function coreQueryTokens(value: string): string[] {
  const tokens: string[] = []
  const push = (token: string): void => {
    if (token.length >= 2 && !QUERY_GENERIC_TOKENS.has(token) && !tokens.includes(token)) tokens.push(token)
  }
  for (const word of value.match(/[a-z0-9]{2,}/g) ?? []) push(word)
  const chinese = value.replace(/[a-z0-9]+/g, '')
  for (const size of [4, 3, 2]) {
    for (let index = 0; index + size <= chinese.length; index += 1) {
      push(chinese.slice(index, index + size))
    }
  }
  return tokens
}

function wikiQueryCandidates(query: string): string[] {
  const cleaned = simplifyTutorialQuery(query)
  const normalized = normalizeTutorialQuery(query)
  const short = trimQueryActions(cleaned)
  const candidates: string[] = []
  const push = (value: string): void => {
    if (value && value.length >= 1 && !candidates.includes(value)) candidates.push(value)
  }
  push(short)
  push(cleaned)
  push(normalized)
  for (const token of coreQueryTokens(short)) push(token)
  push(query.trim().replace(/\s+/g, ''))
  return candidates.slice(0, 12)
}

const WIKI_REQUEST_TIMEOUT_MS = 6000
const WIKI_BING_TIMEOUT_MS = 10000

function withWikiTimeout<T>(task: Promise<T>, ms = WIKI_REQUEST_TIMEOUT_MS): Promise<T> {
  return new Promise<T>((resolve, reject) => {
    const timer = window.setTimeout(() => reject(new Error('请求超时')), ms)
    task.then(
      (value) => {
        window.clearTimeout(timer)
        resolve(value)
      },
      (cause) => {
        window.clearTimeout(timer)
        reject(cause)
      },
    )
  })
}

function compactLiveText(value: string): string {
  return value.toLowerCase().replace(/\s+/g, '').replace(/[^\u4e00-\u9fa5a-z0-9]/g, '')
}

function liveScore(entry: TutorialEntry, query: string, simplified: string): number {
  const core = trimQueryActions(simplified)
  const title = compactLiveText(entry.title)
  const summary = compactLiveText(entry.summary)
  if (!title) return 0
  const keys = Array.from(new Set([compactLiveText(query), compactLiveText(simplified), compactLiveText(core)].filter(Boolean)))
  let score = 0
  for (const key of keys) {
    if (title === key) score = Math.max(score, 150 + Math.min(key.length, 6) * 4)
    else if (title.startsWith(key)) score = Math.max(score, 110)
    else if (title.includes(key)) score = Math.max(score, 82)
    else if (summary.includes(key)) score = Math.max(score, 34)
  }
  const tokens = Array.from(new Set([...coreQueryTokens(core || simplified || query), ...queryTokens(simplified || query)]))
    .filter((token) => token.length >= 2 || /[a-z0-9]/.test(token))
  let titleHits = 0
  let summaryHits = 0
  for (const token of tokens) {
    if (title.includes(token)) titleHits += 1
    else if (summary.includes(token)) summaryHits += 1
  }
  if (titleHits > 0) score += Math.min(titleHits, 6) * 8
  if (summaryHits > 0) score += Math.min(summaryHits, 4) * 2
  if (score === 0 && tokens.some((token) => title.includes(token) || summary.includes(token))) score = 6
  if (title.length > 42) score -= 5
  if (/^(首页|百科|分类|帮助|最近更改|随机页面)$/.test(entry.title)) score -= 50
  return Math.max(score, 0)
}

export function scoreLiveTutorial(entry: TutorialEntry, query: string): number {
  return liveScore(entry, query, simplifyTutorialQuery(query))
}

export function hasStrongTutorialMatch(entries: TutorialEntry[], query: string): boolean {
  const simplified = simplifyTutorialQuery(query)
  return entries.some((entry) => liveScore(entry, query, simplified) >= 34)
}

export async function searchWikiLive(query: string): Promise<TutorialEntry[]> {
  const startedAt = Date.now()
  const candidates = wikiQueryCandidates(query)
  if (candidates.length === 0) return []
  const terms = candidates.slice(0, 4)
  let failedPages = 0
  const pageResults = await Promise.all(
    terms.map((term) =>
      withWikiTimeout(fetchWikiSearchPage(term, 0, 50)).then(
        (page) => ({ ok: true, page }),
        () => {
          failedPages += 1
          return { ok: false, page: { rows: [] as WikiSearchRow[], total: 0 } }
        },
      ),
    ),
  )
  if (failedPages === pageResults.length) {
    throw new Error('百科请求失败')
  }
  let bestTerm = terms[0]!
  let bestCount = 0
  const rows: WikiSearchRow[] = []
  pageResults.forEach((result, index) => {
    const page = result.page
    if (page.rows.length > bestCount) {
      bestCount = page.rows.length
      bestTerm = terms[index]!
    }
    rows.push(...page.rows)
  })
  if (rows.length === 0) return []
  const remaining = WIKI_REQUEST_TIMEOUT_MS - (Date.now() - startedAt)
  const second = remaining >= 400
    ? await withWikiTimeout(fetchWikiSearchPage(bestTerm, 50, 50), remaining).catch(() => ({ rows: [], total: 0 }))
    : { rows: [], total: 0 }
  const merged = [...rows, ...second.rows]
  const seen = new Set<string>()
  const output: TutorialEntry[] = []
  const cleaned = query.trim()
  const simplified = simplifyTutorialQuery(query)
  for (const row of merged) {
    const title = typeof row.title === 'string' ? row.title.trim() : ''
    const titleKey = compactLiveText(title)
    if (!title || seen.has(titleKey)) continue
    seen.add(titleKey)
    const entry: TutorialEntry = {
      id: `wiki:${title}`,
      title,
      aliases: [],
      category: classifyTutorialTitle(title),
      categoryLabel: 'Minecraft Wiki',
      summary: stripHtml(String(row.snippet ?? '')) || '来自 Minecraft Wiki 的词条。',
      steps: [],
      source: 'wiki' as const,
      sourceLabel: 'Minecraft Wiki',
      url: wikiLink(title),
    }
    if (liveScore(entry, cleaned, simplified) > 0) output.push(entry)
  }
  output.sort((left, right) => liveScore(right, cleaned, simplified) - liveScore(left, cleaned, simplified))
  return output.slice(0, 60)
}

async function fetchMcmodSearchPage(term: string, page: number): Promise<TutorialEntry[]> {
  const url = `https://search.mcmod.cn/s?key=${encodeURIComponent(term)}&mold=0${page > 1 ? `&page=${page}` : ''}`
  const text = await fetchRemoteText(url)
  const doc = new DOMParser().parseFromString(text.body, 'text/html')
  const entries: TutorialEntry[] = []
  for (const node of Array.from(doc.querySelectorAll('.result-item'))) {
    const head = node.querySelector('.head')
    const link = head?.querySelector('a[href]:not(.class-category a)') || node.querySelector('.head > a[href]')
    let href = link?.getAttribute('href') || ''
    if (href.startsWith('//www.mcmod.cn/')) href = `https:${href}`
    else if (href.startsWith('/')) href = `https://www.mcmod.cn${href}`
    const title = stripHtml(link?.textContent || '')
    if (!title || !href.startsWith('https://www.mcmod.cn/')) continue
    const body = stripHtml(node.querySelector('.body')?.textContent || '')
      .replace(/\[(?:mark:[^\]]*|[a-z0-9]+:[^\]]*)\]/gi, '')
      .trim()
    const summary = body.slice(0, 160) || '来自 MC 百科的词条。'
    entries.push({
      id: `mcmod:${href}`,
      title,
      aliases: [],
      category: 'survival',
      categoryLabel: 'MC 百科',
      summary,
      steps: [],
      source: 'mcmod',
      sourceLabel: 'MC 百科',
      url: href,
    })
  }
  return entries
}

export async function searchMcmodLive(query: string): Promise<TutorialEntry[]> {
  const candidates = wikiQueryCandidates(query)
  if (candidates.length === 0) return []
  const terms = candidates.slice(0, 3)
  let failedPages = 0
  let succeededPages = 0
  const batches = await Promise.all(
    terms.map(async (term) =>
      Promise.all(
        [1, 2, 3].map((page) =>
          withWikiTimeout(fetchMcmodSearchPage(term, page)).then(
            (entries) => {
              succeededPages += 1
              return entries
            },
            () => {
              failedPages += 1
              return [] as TutorialEntry[]
            },
          ),
        ),
      ),
    ),
  )
  if (succeededPages === 0 && failedPages > 0) {
    throw new Error('MC 百科请求失败')
  }
  const seen = new Set<string>()
  const seenTitle = new Set<string>()
  const output: TutorialEntry[] = []
  const cleaned = query.trim()
  const simplified = simplifyTutorialQuery(query)
  for (const batch of batches) {
    for (const entry of batch.flat()) {
      const titleKey = compactLiveText(entry.title)
      if (seen.has(entry.url) || (titleKey && seenTitle.has(titleKey))) continue
      seen.add(entry.url)
      if (titleKey) seenTitle.add(titleKey)
      if (liveScore(entry, cleaned, simplified) > 0) output.push(entry)
    }
  }
  output.sort((left, right) => liveScore(right, cleaned, simplified) - liveScore(left, cleaned, simplified))
  return output.slice(0, 60)
}

const BING_BLOCKED_HOSTS = [
  /(^|\.)baike\.baidu\.com$/i,
  /(^|\.)hanyuguoxue\.com$/i,
  /(^|\.)zdic\.net$/i,
  /(^|\.)hgcha\.com$/i,
  /(^|\.)cambridge\.org$/i,
  /(^|\.)poki\.com$/i,
  /(^|\.)music\.163\.com$/i,
  /(^|\.)yhdmtv\.cc$/i,
  /(^|\.)yh-dmtv\.com\.cn$/i,
  /(^|\.)animetv\.com\.cn$/i,
  /(^|\.)epilight\.com\.cn$/i,
  /(^|\.)apps\.microsoft\.com$/i,
  /(^|\.)classic\.minecraft\.net$/i,
  /(^|\.)xiaoyuzhoufm\.com$/i,
  /(^|\.)wenku\.baidu\.com$/i,
  /(^|\.)terraria\.wiki\.gg$/i,
  /(^|\.)stardewvalleywiki\.com$/i,
  /(^|\.)douyin\.com$/i,
  /(^|\.)iesdouyin\.com$/i,
]

const BING_GENERIC_TITLE = /官方网站|欢迎来到|百度百科|汉语|字典|词典|翻译|小红书 - |Poki|维基词典|音乐|歌曲|免费下载|Microsoft Store|游戏体验区|官网|在线玩/i

const BING_UNSAFE_CONTENT = /色情|成人视频|成人网站|av在线|约炮|裸聊|博彩|赌场|赌博|外围|淫秽|做爱|情色|porn|hentai|sex(?:\b|video)/i

const MINECRAFT_TRUSTED_HOSTS = [
  /(^|\.)minecraft\.wiki$/i,
  /(^|\.)minecraft\.fandom\.com$/i,
  /(^|\.)minecraft\.net$/i,
  /(^|\.)mcmod\.cn$/i,
  /(^|\.)mc\.163\.com$/i,
  /(^|\.)mcbbs\.net$/i,
  /(^|\.)minecraftforge\.net$/i,
  /(^|\.)fabricmc\.net$/i,
  /(^|\.)neoforged\.net$/i,
  /(^|\.)modrinth\.com$/i,
  /(^|\.)curseforge\.com$/i,
  /(^|\.)planetminecraft\.com$/i,
  /(^|\.)mcpedl\.com$/i,
  /(^|\.)optifine\.net$/i,
  /(^|\.)namemc\.com$/i,
  /(^|\.)wiki\.vg$/i,
  /(^|\.)ohmymc\.com$/i,
  /(^|\.)minebbs\.com$/i,
  /(^|\.)littleskin\.cn$/i,
]

const MINECRAFT_PLATFORM_HOSTS = [
  /(^|\.)bilibili\.com$/i,
  /(^|\.)zhihu\.com$/i,
  /(^|\.)jingyan\.baidu\.com$/i,
  /(^|\.)3dmgame\.com$/i,
  /(^|\.)gamersky\.com$/i,
  /(^|\.)tieba\.baidu\.com$/i,
]

const MINECRAFT_CONTENT_PATTERN = /我的世界|minecraft|mcmod|mcbbs|红石|命令方块|基岩版|java版|材质包|光影包|皮肤站|整合包|模组包|苦力怕|末影人|末影龙|凋灵|下界|刷怪塔|附魔台|酿造台|活塞门|村民交易|区块加载|littleskin|curseforge|modrinth|optifine|neoforge|fabricmc|minecraftforge|hmcl|pcl2/i

function safeDecodePath(pathname: string): string {
  try {
    return decodeURIComponent(pathname)
  } catch {
    return pathname
  }
}

function isAllowedWebSource(host: string, pathname: string, title: string, snippet: string): boolean {
  const path = safeDecodePath(pathname)
  const haystack = `${title} ${snippet} ${path}`
  if (BING_UNSAFE_CONTENT.test(haystack)) return false
  if (BING_BLOCKED_HOSTS.some((pattern) => pattern.test(host))) return false
  if (host === 'wiki.biligame.com' && !pathname.startsWith('/mc/')) return false
  if (host === 'wiki.biligame.com' && pathname.startsWith('/mc/')) return true
  if (MINECRAFT_TRUSTED_HOSTS.some((pattern) => pattern.test(host))) return true
  if (!MINECRAFT_PLATFORM_HOSTS.some((pattern) => pattern.test(host))) return false
  if (host === 'bilibili.com' && !pathname.includes('/video/')) return false
  return MINECRAFT_CONTENT_PATTERN.test(haystack)
}

const BING_RSS_TIMEOUT_MS = 3600
const BING_HTML_TIMEOUT_MS = 3200

const BING_TOPIC_ACTIONS = [
  '使用方法',
  '使用教程',
  '驯服',
  '驯化',
  '繁殖',
  '养殖',
  '种植',
  '骑乘',
  '喂养',
  '治疗',
  '击杀',
  '打败',
  '召唤',
  '生成',
  '刷新',
  '获取',
  '获得',
  '制作',
  '合成',
  '建造',
  '搭建',
  '激活',
  '染色',
  '升级',
  '修复',
  '附魔',
  '酿造',
  '炼药',
  '交易',
  '寻找',
  '找到',
  '挖掘',
  '采集',
  '收获',
  '加工',
  '烹饪',
  '钓鱼',
  '控制',
  '方法',
  '教程',
  '攻略',
  '用途',
  '作用',
  '用法',
]

const BING_TOPIC_PREFIX_ACTIONS = [
  '驯服',
  '驯化',
  '繁殖',
  '养殖',
  '种植',
  '喂养',
  '治疗',
  '击杀',
  '打败',
  '召唤',
  '生成',
  '获取',
  '获得',
  '制作',
  '合成',
  '建造',
  '搭建',
  '激活',
  '染色',
  '升级',
  '修复',
  '附魔',
  '酿造',
  '炼药',
  '寻找',
  '找到',
  '挖掘',
  '采集',
  '收获',
  '加工',
  '烹饪',
  '钓鱼',
]

function bingTopicHead(base: string): string {
  let text = base
  let changed = true
  while (changed && text.length >= 4) {
    changed = false
    for (const action of BING_TOPIC_ACTIONS) {
      if (text.endsWith(action) && text.length - action.length >= 2) {
        text = text.slice(0, -action.length)
        changed = true
        break
      }
    }
  }
  for (const action of BING_TOPIC_PREFIX_ACTIONS) {
    if (text.startsWith(action) && text.length - action.length >= 2) {
      return text.slice(action.length)
    }
  }
  return text
}

function bingQueryVariants(query: string): string[] {
  const simplified = simplifyTutorialQuery(query)
  const core = trimQueryActions(simplified)
  const base = core || simplified || query.trim()
  if (!base) return []
  const variants: string[] = []
  const push = (value: string): void => {
    const text = value.trim()
    if (text && !variants.includes(text)) variants.push(text)
  }
  if (/[\u4e00-\u9fa5]/.test(base)) {
    const head = bingTopicHead(base)
    push(`我的世界${base}`)
    if (head !== base) push(`我的世界${head}`)
    if (/^红石/.test(base) && base.length >= 4) push(`我的世界${base.slice(2)}`)
    if (/命令|指令/.test(base)) {
      const commandCore = base.replace(/命令|指令|怎么|如何|用|队友|玩家|朋友|别人|给|把/g, '')
      if (commandCore.includes('传送')) push('我的世界传送指令')
      if (commandCore.includes('召唤')) push('我的世界召唤指令')
      if (commandCore.includes('天气')) push('我的世界天气指令')
      if (commandCore.includes('附魔')) push('我的世界附魔指令')
      if (commandCore.includes('时间')) push('我的世界时间指令')
      if (commandCore.includes('模式')) push('我的世界模式指令')
      if (commandCore.length >= 2) push(`我的世界${commandCore}指令`)
    } else if (head === base && base.length >= 4) {
      const prefix3 = base.slice(0, 3)
      if (!QUERY_GENERIC_TOKENS.has(prefix3)) push(`我的世界${prefix3}`)
      const prefix2 = base.slice(0, 2)
      if (!QUERY_GENERIC_TOKENS.has(prefix2)) push(`我的世界${prefix2}`)
    }
    push(`我的世界 ${base}`)
    if (variants.length < 8) push(`Minecraft ${base}`)
  } else {
    push(`Minecraft ${base}`)
    push(`Minecraft ${base} tutorial`)
    push(`${base} minecraft tutorial`)
  }
  return variants.slice(0, 8)
}

function bingResultScore(query: string, title: string, snippet: string, href: string): number {
  let host = ''
  let pathname = ''
  try {
    const parsed = new URL(href)
    host = parsed.hostname.replace(/^www\./, '').toLowerCase()
    pathname = parsed.pathname
  } catch {
    return -1
  }
  if (BING_BLOCKED_HOSTS.some((pattern) => pattern.test(host))) return -1
  if (!pathname || pathname === '/') return -1
  if (!isAllowedWebSource(host, pathname, title, snippet)) return -1
  if (BING_GENERIC_TITLE.test(title) && !/minecraft|我的世界/i.test(title)) return -1
  if (/^zh\.minecraft\.wiki$|^minecraft\.wiki$/.test(host) && /^\/$/.test(pathname)) return -1
  const simplified = simplifyTutorialQuery(query)
  const core = trimQueryActions(simplified).toLowerCase()
  if (!core) return -1
  const head = bingTopicHead(core)
  const titleHay = title.toLowerCase().replace(/\s+/g, '')
  const bodyHay = `${title} ${snippet}`.toLowerCase().replace(/\s+/g, '')
  const whole = bodyHay.includes(core)
  const tokens = coreQueryTokens(core)
  const tokenHits = tokens.filter((token) => bodyHay.includes(token)).length
  const titleHits = tokens.filter((token) => titleHay.includes(token)).length
  const titleHasCore = titleHay.includes(core)
  const titleHasHead = head.length >= 2 && titleHay.includes(head)
  if (!whole && tokenHits === 0) return -1
  if (!whole && !titleHasCore && tokenHits < 2 && !(head !== core && titleHasHead)) return -1
  let score = 0
  if (whole) score += 40
  if (titleHasCore) score += 30
  score += Math.min(tokenHits, 4) * 7 + Math.min(titleHits, 3) * 6
  if (/教程|攻略|教学|教你|手把手|新手|怎么做|制作|方法|技巧|大全|指令|指南|打法|建造|tutorial|guide|how to/i.test(title)) score += 8
  if (/^zh\.minecraft\.wiki$|^minecraft\.wiki$/.test(host)) score += 26
  else if (/mcmod\.cn$/.test(host)) score += 22
  else if (/^bilibili\.com$/.test(host) && pathname.includes('/video/')) score += 10
  else if (/zhihu\.com$/.test(host)) score += 10
  else if (/mc\.163\.com$/.test(host)) score += 8
  else if (/3dmgame\.com$|gamersky\.com$/.test(host)) score += 8
  else if (/ohmymc\.com$/.test(host)) score += 8
  else if (/jingyan\.baidu\.com$/.test(host)) score += 8
  return score >= 18 ? score : -1
}

function parseBingScored(body: string, query: string, xml: boolean): Array<{ entry: TutorialEntry; score: number }> {
  const scored: Array<{ entry: TutorialEntry; score: number }> = []
  const seen = new Set<string>()
  const addEntry = (title: string, href: string, snippet: string): void => {
    if (!title || seen.has(href)) return
    const score = bingResultScore(query, title, snippet, href)
    if (score < 0) return
    seen.add(href)
    let host = ''
    try {
      host = new URL(href).hostname.replace(/^www\./, '')
    } catch {
      return
    }
    scored.push({
      score,
      entry: {
        id: `web:${href}`,
        title,
        aliases: [],
        category: 'survival',
        categoryLabel: '网页攻略',
        summary: snippet.slice(0, 180) || `${host} 的相关教程与资料。`,
        steps: [],
        source: 'web',
        sourceLabel: host,
        url: href,
      },
    })
  }
  if (xml) {
    const doc = new DOMParser().parseFromString(body, 'text/xml')
    for (const node of Array.from(doc.querySelectorAll('item'))) {
      const title = stripHtml(node.querySelector('title')?.textContent || '')
      let href = node.querySelector('link')?.textContent?.trim() || ''
      if (href.startsWith('//')) href = `https:${href}`
      const snippet = stripHtml(node.querySelector('description')?.textContent || '')
      addEntry(title, href, snippet)
    }
  } else {
    const doc = new DOMParser().parseFromString(body, 'text/html')
    for (const node of Array.from(doc.querySelectorAll('li.b_algo'))) {
      const link = node.querySelector('h2 a[href]') as HTMLAnchorElement | null
      let href = link?.getAttribute('href') || ''
      if (href.startsWith('//')) href = `https:${href}`
      if (/bing\.com|go\.microsoft\.com/i.test(href)) continue
      const title = stripHtml(link?.textContent || '')
      const snippet = stripHtml(node.querySelector('.b_caption p, .b_snippet, .b_lineclamp2, .b_lineclamp3, .b_algoSlug')?.textContent || '')
      addEntry(title, href, snippet)
    }
  }
  return scored
}

function finalizeBingScored(scored: Array<{ entry: TutorialEntry; score: number }>): TutorialEntry[] {
  const sorted = [...scored].sort((left, right) => right.score - left.score)
  const seenUrl = new Set<string>()
  const perHost = new Map<string, number>()
  const output: TutorialEntry[] = []
  for (const item of sorted) {
    if (seenUrl.has(item.entry.url)) continue
    try {
      const parsed = new URL(item.entry.url)
      const host = parsed.hostname.replace(/^www\./, '').toLowerCase()
      if (!isAllowedWebSource(host, parsed.pathname, item.entry.title, item.entry.summary)) continue
    } catch {
      continue
    }
    seenUrl.add(item.entry.url)
    const host = item.entry.sourceLabel
    const count = perHost.get(host) ?? 0
    if (count >= 3) continue
    perHost.set(host, count + 1)
    output.push(item.entry)
    if (output.length >= 24) break
  }
  return output
}

function bingUrl(query: string, xml: boolean): string {
  const prefix = xml
    ? 'https://cn.bing.com/search?format=rss&q='
    : 'https://cn.bing.com/search?q='
  return `${prefix}${encodeURIComponent(query)}&setlang=zh-CN&cc=CN`
}

async function fetchBingBodies(queries: string[], xml: boolean, timeoutMs: number): Promise<string[]> {
  const settled = await Promise.allSettled(
    queries.map((query) => withWikiTimeout(fetchRemoteText(bingUrl(query, xml)), timeoutMs)),
  )
  return settled
    .filter((item): item is PromiseFulfilledResult<RemoteTextResult> => item.status === 'fulfilled')
    .map((item) => item.value.body)
}

function mergeBingBodies(bodies: string[], query: string, xml: boolean, seenUrl: Set<string>, target: Array<{ entry: TutorialEntry; score: number }>): void {
  for (const body of bodies) {
    for (const item of parseBingScored(body, query, xml)) {
      if (seenUrl.has(item.entry.url)) continue
      seenUrl.add(item.entry.url)
      target.push(item)
    }
  }
}

export async function searchBingLive(query: string): Promise<TutorialEntry[]> {
  const cleaned = query.trim()
  if (!cleaned) return []
  const variants = bingQueryVariants(cleaned)
  if (variants.length === 0) return []
  const startedAt = Date.now()
  const scored: Array<{ entry: TutorialEntry; score: number }> = []
  const seenUrl = new Set<string>()
  const rssBodies = await fetchBingBodies(variants, true, Math.min(BING_RSS_TIMEOUT_MS, WIKI_BING_TIMEOUT_MS - 1200))
  mergeBingBodies(rssBodies, cleaned, true, seenUrl, scored)
  if (scored.length === 0) {
    const remaining = WIKI_BING_TIMEOUT_MS - (Date.now() - startedAt)
    if (remaining >= 700) {
      const htmlBodies = await fetchBingBodies(variants.slice(0, 3), false, Math.min(BING_HTML_TIMEOUT_MS, remaining))
      mergeBingBodies(htmlBodies, cleaned, false, seenUrl, scored)
    }
  }
  return finalizeBingScored(scored)
}
