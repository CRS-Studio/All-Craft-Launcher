import type { LauncherLanguage } from './i18n'

export type AgreementDocId = 'terms' | 'privacy'

export interface AgreementSection {
  heading: string
  body: string[]
}

export interface AgreementDoc {
  title: string
  updated: string
  intro: string
  sections: AgreementSection[]
}

export interface AgreementStrings {
  mainTitle: string
  termsTitle: string
  privacyTitle: string
  read: string
  unread: string
  progress: string
  continueLabel: string
  backLabel: string
  updatedLabel: string
  consentHint: string
  docs: Record<AgreementDocId, AgreementDoc>
}

export const ONLINE_AGREEMENT_VERSION = 4
export const ONLINE_AGREEMENT_SCOPE = 'local'

export function onlineAgreementKey(accountId: string): string {
  return `acl.online.agreement.v${ONLINE_AGREEMENT_VERSION}.${accountId || ONLINE_AGREEMENT_SCOPE}`
}

export function hasAcceptedOnlineAgreement(accountId: string): boolean {
  try {
    const raw = window.localStorage.getItem(onlineAgreementKey(accountId || ONLINE_AGREEMENT_SCOPE))
    if (!raw) return false
    const parsed = JSON.parse(raw) as { version?: number }
    return parsed.version === ONLINE_AGREEMENT_VERSION
  } catch {
    return false
  }
}

export function acceptOnlineAgreement(accountId: string): void {
  window.localStorage.setItem(
    onlineAgreementKey(accountId || ONLINE_AGREEMENT_SCOPE),
    JSON.stringify({ version: ONLINE_AGREEMENT_VERSION, acceptedAt: Math.floor(Date.now() / 1000) }),
  )
}

const zhCn: AgreementStrings = {
  "mainTitle": "需阅读并同意ACL联机服务条款和隐私政策才可使用联机功能",
  "termsTitle": "ACL 联机服务条款",
  "privacyTitle": "ACL 联机隐私政策",
  "read": "已读",
  "unread": "未读",
  "progress": "已读",
  "continueLabel": "继续",
  "backLabel": "返回上一级",
  "updatedLabel": "更新日期",
  "consentHint": "阅读即代表您同意我们的相关条款",
  "docs": {
    "terms": {
      "title": "ACL 联机服务条款",
      "updated": "2027年1月1日",
      "intro": "本条款适用于 ACL 的联机大厅、房间、服务器、好友和开服功能。使用前请阅读《ACL 联机隐私政策》；不同意请勿使用。",
      "sections": [
        {
          "heading": "一、适用范围",
          "body": [
            "使用联机功能需遵守你所在地的法律、Minecraft 最终用户许可协议和 Microsoft 服务条款。未成年人应在监护人同意和指导下使用。",
            "联机功能受地区、网络、设备、游戏版本和第三方服务影响，ACL 不保证所有环境都能正常使用全部功能。"
          ]
        },
        {
          "heading": "二、联机如何工作",
          "body": [
            "ACL 只提供大厅列表、房间入口、邀请和开服工具，不托管游戏世界、存档或联机流量。",
            "ACL 房间由房主电脑运行，经 Terracotta 和公共 EasyTier 节点、STUN 建立连接；直连失败时流量可能经第三方中继转发。连接成功率、延迟、丢包和稳定性取决于双方网络及第三方节点，ACL 不作保证。",
            "房间和已发布服务器的信息通过公共 MQTT 代理发布，任何能访问该代理的人都可以查看、保存或转发。请勿在名称或描述中填写真实姓名、住址、学校、联系方式等个人信息。",
            "本机添加的服务器地址默认不上传，登录 ACL 账号并选择发布后才会公开。"
          ]
        },
        {
          "heading": "三、账号与使用规范",
          "body": [
            "创建或发布房间、加入 ACL 房间以及使用好友功能需要登录 ACL 账号。账号、好友、邀请和消息保存在本机，请保管好设备、系统账户和密码；因设备丢失、恶意软件或弱密码造成的损失由你自行承担。",
            "不得发布违法、色情、暴力、赌博、诈骗、钓鱼、恶意程序、侵权、骚扰、辱骂、仇恨、威胁、隐私泄露或危害未成年人的内容；不得攻击、扫描、压测他人设备、账号或网络，不得刷屏、滥发邀请或冒用 ACL、微软工作人员身份。",
            "房主对房间名称、规则、模组、插件、资源包、服务器软件和存档安全负责。模组、插件、资源包可能修改客户端文件、执行代码、收集信息或导致崩溃，加入前请自行判断来源并承担风险。",
            "ACL 可能对公开名称和描述做关键词过滤或抽查，但无法审核全部内容，也不代表认可或担保房间内容。违规或侵权内容由发布者承担责任，可通过 ACL 官方发布渠道反馈。"
          ]
        },
        {
          "heading": "四、第三方服务与风险",
          "body": [
            "联机依赖公共 MQTT 代理、EasyTier 公共节点与中继、STUN、微软账号服务、Microsoft Store、Minecraft 客户端与服务、外部服务器及其反作弊系统。这些服务由各自运营方提供，适用其条款和隐私政策，ACL 不对其可用性、延迟、封禁决定、日志或内容负责。",
            "联机连接会向对端、第三方节点或外部服务器暴露你的 IP 地址、端口、网络类型、游戏用户名、房间码、服务器地址、连接时间和延迟。家庭宽带地址和公开端口可能被扫描、探测、骚扰或攻击，开启端口映射、防火墙规则或公网监听前请自行做好访问控制。",
            "房主电脑承担房间运行、带宽、电量和性能。房主退出游戏、断网、电脑休眠或关机后房间立即不可用；存档损坏、丢失、被覆盖或被其他玩家破坏的风险由房主承担，ACL 不提供存档备份、恢复或托管。",
            "联机可能出现延迟、卡顿、掉线、版本不兼容、模组冲突、数据不同步、作弊、外挂、捣乱、骚扰、欺诈、恶意文件、账号被盗、信息泄露、服务中断或第三方封禁。请自行评估风险并备份重要存档和设备数据。"
          ]
        },
        {
          "heading": "五、免责声明与责任限制",
          "body": [
            "在法律允许的最大范围内，联机功能按现状提供，不作适销性、特定用途适用性、不侵权、无中断、无错误、安全或兼容性担保。",
            "在法律允许的最大范围内，ACL 及其开发者不对间接损失、附带损失、惩罚性损失、利润损失、数据或存档丢失、设备损坏、账号封禁、第三方索赔、名誉损害等承担责任，即使已被告知可能发生此类损失。",
            "ACL 不对其他用户、房主、外部服务器、第三方节点、公共代理、网络运营商、微软、Mojang 或不可抗力造成的行为、内容、中断、泄露或损失负责。对可归责损失的总责任不超过你在过去十二个月就该功能实际向 ACL 支付的费用；未付费则为零。",
            "本条不排除或限制依法不能排除或限制的责任，包括因故意或重大过失造成的人身损害责任。"
          ]
        },
        {
          "heading": "六、变更、终止与争议",
          "body": [
            "ACL 可因功能调整、安全维护、法律要求或运营安排修改本条款和隐私政策，并在启动器内更新版本，要求你重新阅读确认。",
            "你可以随时停止使用联机功能、离开房间、下架服务器、关闭公开房间或退出 ACL 账号。违反本条款时，ACL 可限制或终止你使用联机功能；终止不影响此前产生的责任，也不影响免责、责任限制和争议解决条款继续有效。",
            "本条款部分内容无效或不可执行的，不影响其他条款的效力。本条款适用中华人民共和国法律；争议先友好协商，协商不成的，提交 ACL 开发者住所地有管辖权的人民法院处理。法律允许的范围内以中文版本为准。"
          ]
        }
      ]
    },
    "privacy": {
      "title": "ACL 联机隐私政策",
      "updated": "2027年1月1日",
      "intro": "本政策说明 ACL 联机功能如何处理你的信息。与联机无关的本地游戏、皮肤、下载、镜像测速和更新数据不在本政策范围内。",
      "sections": [
        {
          "heading": "一、保存在本机的信息",
          "body": [
            "ACL 账号信息包括 ACL ID、用户名、密码哈希与盐值、创建时间、关联的微软账号标识和显示名、当前登录状态；密码只保存哈希，不保存明文。",
            "好友与消息信息包括好友关系、好友申请、房间邀请、加入申请、备注以及启动器内的联机消息记录。",
            "房间与服务器信息包括你创建或发布的房间名称、描述、房间码、游戏版本、人数、分类，以及服务器名称、描述、地址、端口和是否公开。",
            "以上信息保存在本机应用数据目录和浏览器本地存储中，不上传至 ACL 自有服务器。当前不提供云端备份，清除应用数据或卸载应用会删除这些记录。"
          ]
        },
        {
          "heading": "二、公开到联机大厅的信息",
          "body": [
            "创建公开房间或发布服务器时，ACL 会将名称、描述、房间码、房主用户名、房主 ACL ID、游戏版本、人数、分类和模组数量发布到公共 MQTT 消息代理；服务器信息还包括地址与端口。",
            "仅在本机添加服务器不会发布信息，登录 ACL 账号并选择发布后才会进入联机大厅。消息未加密、未鉴权，任何能连接该代理的第三方均可读取和转发，请勿填写个人信息。",
            "关闭房间或下架服务器时，ACL 会尝试发布空消息撤回展示；代理故障、网络中断或消息已被转发时撤回可能失败，相关信息仍可能被缓存或传播。"
          ]
        },
        {
          "heading": "三、联机连接产生的信息",
          "body": [
            "ACL 房间通过 Terracotta 使用公共 EasyTier 节点和 STUN 服务建立连接。连接期间，你的 IP 地址、网络端口、网络类型、延迟、游戏用户名和房间码可能发送给对端及上述第三方节点；直连失败时流量经公共中继节点转发。",
            "加入外部服务器或基岩版服务器时，由游戏客户端直接连接，ACL 只负责启动游戏并传入地址，不参与后续通信，也不读取游戏内聊天或通信内容。",
            "ACL 不记录联机流量，不保存房间内聊天内容，也不控制第三方节点、外部服务器和公共代理的日志行为。"
          ]
        },
        {
          "heading": "四、第三方服务与共享",
          "body": [
            "联机功能涉及公共 MQTT 消息代理、EasyTier 公共节点与中继、STUN、微软账号服务、Microsoft Store、Minecraft 联机服务、外部服务器及其反作弊服务，这些服务适用各自运营方的隐私规则和日志政策。",
            "关联微软账号时，ACL 仅将微软账号标识和显示名保存在本机 ACL 账户中，用于标识正版身份；除非你主动登录微软账号，ACL 不向微软发送 ACL 账号信息。",
            "ACL 不会出售你的个人信息，也不会将本机保存的密码、好友列表或消息记录上传至 ACL 自有服务器。公开到 MQTT 的信息和你主动连接的外部服务信息可能被境内外第三方访问。"
          ]
        },
        {
          "heading": "五、保留、安全与你的选择",
          "body": [
            "本机信息保留至你删除好友、下架服务器、清除应用数据或卸载应用。已公开到 MQTT 的信息保留至被覆盖、撤回或由代理清除；已被第三方复制、缓存或转发的内容无法保证删除。",
            "ACL 采取密码哈希、输入校验、关键词过滤和最小化收集等措施，但互联网传输和本机存储不存在绝对安全。因设备丢失、恶意软件、系统漏洞、网络攻击或第三方服务问题导致的信息泄露，ACL 不承担法律允许范围外的责任。",
            "退出 ACL 账号不会自动删除本机保存的账号记录；如需删除，请在退出后清理应用数据或卸载应用。",
            "你可以不创建公开房间、不发布服务器，仅通过房间码邀请熟人加入；也可以随时删除好友、取消申请或邀请、离开房间、下架服务器、关闭公开选项或退出账号。修改名称和描述时请避免包含个人信息。",
            "未满法定年龄的用户应在监护人同意和指导下使用联机功能，避免公开身份、住址、学校和联系方式。监护人发现未成年人未经同意使用或公开个人信息，可通过 ACL 官方发布渠道反馈，ACL 核实后协助处理本机数据并撤回可控的公开信息。",
            "本政策随功能调整更新，涉及信息范围、公开方式或第三方共享变化时会更新版本并要求重新确认。疑问可通过 ACL 官方发布渠道或项目仓库反馈；本政策与《ACL 联机服务条款》共同适用，信息处理事项以本政策为准。"
          ]
        }
      ]
    }
  }
}

const zhTw: AgreementStrings = {
  "mainTitle": "需閱讀並同意ACL聯機服務條款和隱私政策才可使用聯機功能",
  "termsTitle": "ACL 聯機服務條款",
  "privacyTitle": "ACL 聯機隱私政策",
  "read": "已讀",
  "unread": "未讀",
  "progress": "已讀",
  "continueLabel": "繼續",
  "backLabel": "返回上一級",
  "updatedLabel": "更新日期",
  "consentHint": "閱讀即代表您同意我們的相關條款",
  "docs": {
    "terms": {
      "title": "ACL 聯機服務條款",
      "updated": "2027年1月1日",
      "intro": "本條款適用於 ACL 的聯機大廳、房間、伺服器、好友和開服功能。使用前請閱讀《ACL 聯機隱私政策》；不同意請勿使用。",
      "sections": [
        {
          "heading": "一、適用範圍",
          "body": [
            "使用聯機功能需遵守你所在地的法律、Minecraft 終端使用者許可協議和 Microsoft 服務條款。未成年人應在監護人同意和指導下使用。",
            "聯機功能受地區、網路、裝置、遊戲版本和第三方服務影響，ACL 不保證所有環境都能正常使用全部功能。"
          ]
        },
        {
          "heading": "二、聯機如何工作",
          "body": [
            "ACL 只提供大廳列表、房間入口、邀請和開服工具，不託管遊戲世界、存檔或聯機流量。",
            "ACL 房間由房主電腦執行，經 Terracotta 和公共 EasyTier 節點、STUN 建立連線；直連失敗時流量可能經第三方中繼轉發。連線成功率、延遲、丟包和穩定性取決於雙方網路及第三方節點，ACL 不作保證。",
            "房間和已釋出伺服器的資訊透過公共 MQTT 代理釋出，任何能訪問該代理的人都可以檢視、儲存或轉發。請勿在名稱或描述中填寫真實姓名、住址、學校、聯絡方式等個人資訊。",
            "本機新增的伺服器地址預設不上傳，登入 ACL 賬號並選擇釋出後才會公開。外部伺服器由第三方運營，加入只需微軟正版登入，ACL 只負責啟動遊戲並傳入地址。"
          ]
        },
        {
          "heading": "三、賬號與使用規範",
          "body": [
            "建立或釋出房間、加入 ACL 房間以及使用好友功能需要登入 ACL 賬號。賬號、好友、邀請和訊息儲存在本機，請保管好裝置、系統賬戶和密碼；因裝置丟失、惡意軟體或弱密碼造成的損失由你自行承擔。",
            "不得釋出違法、色情、暴力、賭博、詐騙、釣魚、惡意程式、侵權、騷擾、辱罵、仇恨、威脅、隱私洩露或危害未成年人的內容；不得攻擊、掃描、壓測他人裝置、賬號或網路，不得刷屏、濫發邀請或冒用 ACL、微軟工作人員身份。",
            "房主對房間名稱、規則、模組、外掛、資源包、伺服器軟體和存檔安全負責。模組、外掛、資源包可能修改客戶端檔案、執行程式碼、收集資訊或導致崩潰，加入前請自行判斷來源並承擔風險。",
            "ACL 可能對公開名稱和描述做關鍵詞過濾或抽查，但無法稽核全部內容，也不代表認可或擔保房間內容。違規或侵權內容由釋出者承擔責任，可透過 ACL 官方釋出渠道反饋。"
          ]
        },
        {
          "heading": "四、第三方服務與風險",
          "body": [
            "聯機依賴公共 MQTT 代理、EasyTier 公共節點與中繼、STUN、微軟賬號服務、Microsoft Store、Minecraft 客戶端與服務、外部伺服器及其反作弊系統。這些服務由各自運營方提供，適用其條款和隱私政策，ACL 不對其可用性、延遲、封禁決定、日誌或內容負責。",
            "聯機連線會向對端、第三方節點或外部伺服器暴露你的 IP 地址、埠、網路型別、遊戲使用者名稱、房間碼、伺服器地址、連線時間和延遲。家庭寬頻地址和公開埠可能被掃描、探測、騷擾或攻擊，開啟埠對映、防火牆規則或公網監聽前請自行做好訪問控制。",
            "房主電腦承擔房間執行、頻寬、電量和效能。房主退出遊戲、斷網、電腦休眠或關機後房間立即不可用；存檔損壞、丟失、被覆蓋或被其他玩家破壞的風險由房主承擔，ACL 不提供存檔備份、恢復或託管。",
            "聯機可能出現延遲、卡頓、掉線、版本不相容、模組衝突、資料不同步、作弊、外掛、搗亂、騷擾、欺詐、惡意檔案、賬號被盜、資訊洩露、服務中斷或第三方封禁。請自行評估風險並備份重要存檔和裝置資料。"
          ]
        },
        {
          "heading": "五、免責宣告與責任限制",
          "body": [
            "在法律允許的最大範圍內，聯機功能按現狀提供，不作適銷性、特定用途適用性、不侵權、無中斷、無錯誤、安全或相容性擔保。",
            "在法律允許的最大範圍內，ACL 及其開發者不對間接損失、附帶損失、懲罰性損失、利潤損失、資料或存檔丟失、裝置損壞、賬號封禁、第三方索賠、名譽損害等承擔責任，即使已被告知可能發生此類損失。",
            "ACL 不對其他使用者、房主、外部伺服器、第三方節點、公共代理、網路運營商、微軟、Mojang 或不可抗力造成的行為、內容、中斷、洩露或損失負責。對可歸責損失的總責任不超過你在過去十二個月就該功能實際向 ACL 支付的費用；未付費則為零。",
            "本條不排除或限制依法不能排除或限制的責任，包括因故意或重大過失造成的人身損害責任。"
          ]
        },
        {
          "heading": "六、變更、終止與爭議",
          "body": [
            "ACL 可因功能調整、安全維護、法律要求或運營安排修改本條款和隱私政策，並在啟動器內更新版本，要求你重新閱讀確認。",
            "你可以隨時停止使用聯機功能、離開房間、下架伺服器、關閉公開房間或退出 ACL 賬號。違反本條款時，ACL 可限制或終止你使用聯機功能；終止不影響此前產生的責任，也不影響免責、責任限制和爭議解決條款繼續有效。",
            "本條款部分內容無效或不可執行的，不影響其他條款的效力。本條款適用中華人民共和國法律；爭議先友好協商，協商不成的，提交 ACL 開發者住所地有管轄權的人民法院處理。法律允許的範圍內以中文版本為準。"
          ]
        }
      ]
    },
    "privacy": {
      "title": "ACL 聯機隱私政策",
      "updated": "2027年1月1日",
      "intro": "本政策說明 ACL 聯機功能如何處理你的資訊。與聯機無關的本地遊戲、皮膚、下載、映象測速和更新資料不在本政策範圍內。",
      "sections": [
        {
          "heading": "一、儲存在本機的資訊",
          "body": [
            "ACL 賬號資訊包括 ACL ID、使用者名稱、密碼雜湊與鹽值、建立時間、關聯的微軟賬號標識和顯示名、當前登入狀態；密碼只儲存雜湊，不儲存明文。",
            "好友與訊息資訊包括好友關係、好友申請、房間邀請、加入申請、備註以及啟動器內的聯機訊息記錄。",
            "房間與伺服器資訊包括你建立或釋出的房間名稱、描述、房間碼、遊戲版本、人數、分類，以及伺服器名稱、描述、地址、埠和是否公開。",
            "以上資訊儲存在本機應用資料目錄和瀏覽器本地儲存中，不上傳至 ACL 自有伺服器。當前不提供雲端備份，清除應用資料或解除安裝應用會刪除這些記錄。"
          ]
        },
        {
          "heading": "二、公開到聯機大廳的資訊",
          "body": [
            "建立公開房間或釋出伺服器時，ACL 會將名稱、描述、房間碼、房主使用者名稱、房主 ACL ID、遊戲版本、人數、分類和模組數量釋出到公共 MQTT 訊息代理；伺服器資訊還包括地址與埠。",
            "僅在本機新增伺服器不會發布資訊，登入 ACL 賬號並選擇釋出後才會進入聯機大廳。訊息未加密、未鑑權，任何能連線該代理的第三方均可讀取和轉發，請勿填寫個人資訊。",
            "關閉房間或下架伺服器時，ACL 會嘗試釋出空訊息撤回展示；代理故障、網路中斷或訊息已被轉發時撤回可能失敗，相關資訊仍可能被快取或傳播。"
          ]
        },
        {
          "heading": "三、聯機連線產生的資訊",
          "body": [
            "ACL 房間透過 Terracotta 使用公共 EasyTier 節點和 STUN 服務建立連線。連線期間，你的 IP 地址、網路埠、網路型別、延遲、遊戲使用者名稱和房間碼可能傳送給對端及上述第三方節點；直連失敗時流量經公共中繼節點轉發。",
            "加入外部伺服器或基岩版伺服器時，由遊戲客戶端直接連線，ACL 只負責啟動遊戲並傳入地址，不參與後續通訊，也不讀取遊戲內聊天或通訊內容。",
            "ACL 不記錄聯機流量，不儲存房間內聊天內容，也不控制第三方節點、外部伺服器和公共代理的日誌行為。"
          ]
        },
        {
          "heading": "四、第三方服務與共享",
          "body": [
            "聯機功能涉及公共 MQTT 訊息代理、EasyTier 公共節點與中繼、STUN、微軟賬號服務、Microsoft Store、Minecraft 聯機服務、外部伺服器及其反作弊服務，這些服務適用各自運營方的隱私規則和日誌政策。",
            "關聯微軟賬號時，ACL 僅將微軟賬號標識和顯示名儲存在本機 ACL 賬戶中，用於標識正版身份；除非你主動登入微軟賬號，ACL 不向微軟傳送 ACL 賬號資訊。",
            "ACL 不會出售你的個人資訊，也不會將本機儲存的密碼、好友列表或訊息記錄上傳至 ACL 自有伺服器。公開到 MQTT 的資訊和你主動連線的外部服務資訊可能被境內外第三方訪問。"
          ]
        },
        {
          "heading": "五、保留、安全與你的選擇",
          "body": [
            "本機資訊保留至你刪除好友、下架伺服器、清除應用資料或解除安裝應用。已公開到 MQTT 的資訊保留至被覆蓋、撤回或由代理清除；已被第三方複製、快取或轉發的內容無法保證刪除。",
            "ACL 採取密碼雜湊、輸入校驗、關鍵詞過濾和最小化收集等措施，但網際網路傳輸和本機儲存不存在絕對安全。因裝置丟失、惡意軟體、系統漏洞、網路攻擊或第三方服務問題導致的資訊洩露，ACL 不承擔法律允許範圍外的責任。",
            "退出 ACL 賬號不會自動刪除本機儲存的賬號記錄；如需刪除，請在退出後清理應用資料或解除安裝應用。",
            "你可以不建立公開房間、不釋出伺服器，僅透過房間碼邀請熟人加入；也可以隨時刪除好友、取消申請或邀請、離開房間、下架伺服器、關閉公開選項或退出賬號。修改名稱和描述時請避免包含個人資訊。",
            "未滿法定年齡的使用者應在監護人同意和指導下使用聯機功能，避免公開身份、住址、學校和聯絡方式。監護人發現未成年人未經同意使用或公開個人資訊，可透過 ACL 官方釋出渠道反饋，ACL 核實後協助處理本機資料並撤回可控的公開資訊。",
            "本政策隨功能調整更新，涉及資訊範圍、公開方式或第三方共享變化時會更新版本並要求重新確認。疑問可透過 ACL 官方釋出渠道或專案倉庫反饋；本政策與《ACL 聯機服務條款》共同適用，資訊處理事項以本政策為準。"
          ]
        }
      ]
    }
  }
}

const enUs: AgreementStrings = {
  "mainTitle": "Read and agree to the ACL Online Terms of Service and Privacy Policy to use online features",
  "termsTitle": "ACL Online Terms of Service",
  "privacyTitle": "ACL Online Privacy Policy",
  "read": "Read",
  "unread": "Unread",
  "progress": "Read",
  "continueLabel": "Continue",
  "backLabel": "Back",
  "updatedLabel": "Updated",
  "consentHint": "By reading, you agree to our terms",
  "docs": {
    "terms": {
      "title": "ACL Online Terms of Service",
      "updated": "January 1, 2027",
      "intro": "These terms apply to ACL online lobby, rooms, servers, friends, and hosting tools. Read the ACL Online Privacy Policy before use; do not use these features if you disagree.",
      "sections": [
        {
          "heading": "1. Scope",
          "body": [
            "You must comply with local law, the Minecraft EULA, and Microsoft terms. Minors should use online features with parental consent and guidance.",
            "Online features depend on region, network, device, game version, and third-party services. ACL does not guarantee that every feature works in every environment."
          ]
        },
        {
          "heading": "2. How online play works",
          "body": [
            "ACL only provides the lobby list, room entry, invites, and hosting tools. It does not host game worlds, saves, or online traffic.",
            "ACL rooms run on the host's computer and connect through Terracotta, public EasyTier nodes, and STUN. Traffic may pass through third-party relays when direct connections fail. Connection success, latency, packet loss, and stability depend on both networks and third-party nodes and are not guaranteed.",
            "Room and published server information is published through a public MQTT broker that anyone with access can view, save, or forward. Do not include real names, addresses, schools, or contact details in names or descriptions.",
            "Server addresses added locally are not uploaded by default and become public only after you sign in to an ACL account and choose to publish."
          ]
        },
        {
          "heading": "3. Accounts and conduct",
          "body": [
            "Creating or publishing rooms, joining ACL rooms, and using friend features require an ACL account. Account data, friends, invites, and messages are stored locally; keep your device, system account, and password safe. You bear losses caused by device loss, malware, or weak passwords.",
            "Do not publish illegal, sexual, violent, gambling, fraudulent, phishing, malicious, infringing, harassing, abusive, hateful, threatening, privacy-leaking, or minor-harming content; do not attack, scan, or stress-test other devices, accounts, or networks; do not spam, mass-invite, or impersonate ACL or Microsoft staff.",
            "Hosts are responsible for room names, rules, mods, plugins, resource packs, server software, and save safety. Mods, plugins, and resource packs may modify client files, execute code, collect information, or cause crashes; judge the source before joining and accept the risk.",
            "ACL may filter or sample public names and descriptions but cannot review all content and does not endorse or guarantee rooms. Publishers are responsible for violating or infringing content; report it through ACL official release channels."
          ]
        },
        {
          "heading": "4. Third-party services and risks",
          "body": [
            "Online play depends on public MQTT brokers, EasyTier public nodes and relays, STUN, Microsoft account services, Microsoft Store, Minecraft client and services, external servers, and anti-cheat systems. They are provided by their operators under their own terms and privacy policies; ACL is not responsible for their availability, latency, bans, logs, or content.",
            "Online connections expose your IP address, ports, network type, game username, room code, server address, connection time, and latency to peers, third-party nodes, or external servers. Home IP addresses and public ports may be scanned, probed, harassed, or attacked; secure access control yourself before enabling port forwarding, firewall rules, or public listening.",
            "The host's computer bears room operation, bandwidth, power, and performance. Rooms become unavailable when the host exits the game, disconnects, sleeps, or shuts down. The host bears risks of save corruption, loss, overwriting, or damage by other players; ACL provides no save backup, recovery, or hosting.",
            "Online play may involve lag, stutters, disconnects, version mismatch, mod conflicts, desync, cheating, hacks, griefing, harassment, fraud, malicious files, account theft, data leaks, service outages, or third-party bans. Assess risks yourself and back up important saves and device data."
          ]
        },
        {
          "heading": "5. Disclaimer and liability limits",
          "body": [
            "To the maximum extent permitted by law, online features are provided as is without warranties of merchantability, fitness for a particular purpose, non-infringement, uninterrupted or error-free operation, security, or compatibility.",
            "To the maximum extent permitted by law, ACL and its developers are not liable for indirect, incidental, punitive, or lost-profit damages, data or save loss, device damage, account bans, third-party claims, reputational harm, or other losses, even if advised such losses were possible.",
            "ACL is not responsible for acts, content, outages, leaks, or losses caused by other users, hosts, external servers, third-party nodes, public brokers, network operators, Microsoft, Mojang, or force majeure. Total liability for attributable losses will not exceed the amount you actually paid ACL for the feature in the past twelve months, or zero if unpaid.",
            "This section does not exclude or limit liability that cannot be excluded or limited by law, including personal injury caused by intentional or gross negligence."
          ]
        },
        {
          "heading": "6. Changes, termination, and disputes",
          "body": [
            "ACL may modify these terms and the privacy policy for feature, security, legal, or operational reasons, update the version in the launcher, and require you to read and confirm again.",
            "You may stop using online features, leave rooms, remove servers, stop public rooms, or sign out at any time. If you violate these terms, ACL may restrict or terminate your access to online features. Termination does not affect prior liability or the survival of disclaimers, liability limits, and dispute clauses.",
            "If any part of these terms is invalid or unenforceable, the remaining parts remain effective. These terms are governed by the laws of the People's Republic of China. Disputes should first be negotiated in good faith; failing that, submit to the competent people's court where the ACL developer resides. The Chinese version controls where permitted by law."
          ]
        }
      ]
    },
    "privacy": {
      "title": "ACL Online Privacy Policy",
      "updated": "January 1, 2027",
      "intro": "This policy explains how ACL online features handle your information. Local game, skin, download, mirror speed-test, and update data unrelated to online play are outside this policy.",
      "sections": [
        {
          "heading": "1. Information stored locally",
          "body": [
            "ACL account information includes ACL ID, username, password hash and salt, creation time, linked Microsoft account ID and display name, and current sign-in state. Passwords are stored only as hashes, never in plain text.",
            "Friend and message information includes friend relationships, friend requests, room invites, join requests, notes, and in-launcher online message history.",
            "Room and server information includes names, descriptions, room codes, game versions, player counts, categories of rooms you create or publish, and server names, descriptions, addresses, ports, and public status.",
            "The above is stored in the local app data directory and browser local storage and is not uploaded to ACL's own servers. Cloud backup is not provided; clearing app data or uninstalling deletes these records."
          ]
        },
        {
          "heading": "2. Information published to the lobby",
          "body": [
            "When creating a public room or publishing a server, ACL publishes the name, description, room code, host username, host ACL ID, game version, player count, category, and mod count to a public MQTT broker; server information also includes address and port.",
            "Servers added only locally are not published; they enter the lobby only after you sign in to ACL and choose to publish. Messages are unencrypted and unauthenticated, and any third party able to connect to the broker can read and forward them. Do not include personal information.",
            "When closing a room or removing a server, ACL attempts to publish an empty message to retract it; retraction may fail if the broker fails, the network drops, or the message was already forwarded, and the information may remain cached or spread."
          ]
        },
        {
          "heading": "3. Information generated by online connections",
          "body": [
            "ACL rooms connect via Terracotta using public EasyTier nodes and STUN. During a connection, your IP address, network port, network type, latency, game username, and room code may be sent to peers and the third-party nodes above; traffic passes through public relays when direct connections fail.",
            "When joining external or Bedrock servers, the game client connects directly. ACL only starts the game and passes the address, does not participate in later communication, and does not read in-game chat or communications.",
            "ACL does not record online traffic, does not save in-room chat, and does not control logging by third-party nodes, external servers, or public brokers."
          ]
        },
        {
          "heading": "4. Third-party services and sharing",
          "body": [
            "Online features involve public MQTT brokers, EasyTier public nodes and relays, STUN, Microsoft account services, Microsoft Store, Minecraft online services, external servers, and anti-cheat services, which apply their own operators' privacy rules and logging policies.",
            "When linking a Microsoft account, ACL stores only the Microsoft account ID and display name in the local ACL account to identify premium status. ACL does not send ACL account information to Microsoft unless you actively sign in to Microsoft.",
            "ACL does not sell your personal information and does not upload locally stored passwords, friend lists, or message history to ACL's own servers. Information published to MQTT and information from external services you connect to may be accessed by third parties inside or outside your region."
          ]
        },
        {
          "heading": "5. Retention, security, and your choices",
          "body": [
            "Local information is retained until you delete friends, remove servers, clear app data, or uninstall the app. Information published to MQTT is retained until overwritten, retracted, or cleared by the broker; content copied, cached, or forwarded by third parties cannot be guaranteed to be deleted.",
            "ACL uses password hashing, input validation, keyword filtering, and data minimization, but internet transmission and local storage are never absolutely secure. ACL is not liable beyond what the law allows for disclosure caused by device loss, malware, system vulnerabilities, network attacks, or third-party service issues.",
            "Signing out of an ACL account does not automatically delete locally saved account records; to delete them, clear app data or uninstall the app after signing out.",
            "You may avoid public rooms and published servers and invite acquaintances only by room code. You may delete friends, cancel requests or invites, leave rooms, remove servers, turn off public listing, or sign out at any time. Avoid personal information in names and descriptions.",
            "Minors must use online features with the consent and guidance of a parent or guardian and avoid disclosing identity, address, school, or contact details. Guardians who discover unauthorized use or disclosure by a minor may report it through ACL official release channels; after verification, ACL will help handle local data and retract public information within its control.",
            "This policy is updated with feature changes; changes to information scope, publication, or third-party sharing will update the version and require confirmation again. Questions may be sent through ACL official release channels or the project repository. This policy and the ACL Online Terms of Service apply together; this policy controls information handling."
          ]
        }
      ]
    }
  }
}

export const onlineAgreementStrings: Record<LauncherLanguage, AgreementStrings> = {
  zh_cn: zhCn,
  zh_tw: zhTw,
  en_us: enUs,
}
