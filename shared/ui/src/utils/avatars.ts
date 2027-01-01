export interface BuiltinAvatar {
  id: string
  name: string
  src: string
}

// Minecraft 官方默认皮肤的头像，与皮肤库里的官方皮肤保持一致。
export const BUILTIN_AVATARS: BuiltinAvatar[] = [
  { id: 'steve', name: '史蒂夫', src: '/skins/steve-face.png' },
  { id: 'alex', name: '艾莉克斯', src: '/skins/alex-face.png' },
  { id: 'ari', name: '阿里', src: '/skins/ari-face.png' },
  { id: 'kai', name: '凯', src: '/skins/kai-face.png' },
  { id: 'noor', name: '努尔', src: '/skins/noor-face.png' },
  { id: 'sunny', name: '桑尼', src: '/skins/sunny-face.png' },
  { id: 'zuri', name: '祖里', src: '/skins/zuri-face.png' },
  { id: 'efe', name: '埃菲', src: '/skins/efe-face.png' },
  { id: 'makena', name: '马肯娜', src: '/skins/makena-face.png' },
]
