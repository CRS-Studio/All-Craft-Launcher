export type ThemeId = 'white' | 'green' | 'red' | 'amber' | 'violet' | 'sky' | 'ink'

export type IconThemeId = 'fluent' | 'color'

export interface AppearanceTheme {
  id: ThemeId
  name: string
  bg: string
  surface: string
  surface2: string
  accent: string
  lime: string
  text: string
  textMuted: string
  dark: boolean
}

export const appearanceThemes: AppearanceTheme[] = [
  {
    id: 'white',
    name: '晨白',
    bg: '#ffffff',
    surface: '#ffffff',
    surface2: '#f5f5f5',
    accent: '#1a1a1a',
    lime: '#d0d0d0',
    text: '#111111',
    textMuted: '#777777',
    dark: false,
  },
  {
    id: 'green',
    name: '苔绿',
    bg: '#e5f0e7',
    surface: '#fbfefb',
    surface2: '#f1f7f1',
    accent: '#33754a',
    lime: '#bfe18a',
    text: '#122319',
    textMuted: '#758b7c',
    dark: false,
  },
  {
    id: 'red',
    name: '绯红',
    bg: '#f5eae8',
    surface: '#fffdfc',
    surface2: '#faf4f2',
    accent: '#a34f48',
    lime: '#edc29c',
    text: '#2a1b19',
    textMuted: '#95817e',
    dark: false,
  },
  {
    id: 'amber',
    name: '琥珀',
    bg: '#f7efdd',
    surface: '#fffdf8',
    surface2: '#faf5e9',
    accent: '#9d641d',
    lime: '#e7c675',
    text: '#2a2110',
    textMuted: '#938571',
    dark: false,
  },
  {
    id: 'violet',
    name: '紫晶',
    bg: '#efebf8',
    surface: '#fefcff',
    surface2: '#f7f3fb',
    accent: '#64509c',
    lime: '#d4c4eb',
    text: '#231a35',
    textMuted: '#887d99',
    dark: false,
  },
  {
    id: 'sky',
    name: '晴空',
    bg: '#e7f0f7',
    surface: '#fbfdff',
    surface2: '#f2f8fc',
    accent: '#2f6f9d',
    lime: '#b8d9e8',
    text: '#122330',
    textMuted: '#788f9f',
    dark: false,
  },
  {
    id: 'ink',
    name: '墨夜',
    bg: '#1b211e',
    surface: '#232b26',
    surface2: '#29322d',
    accent: '#93d3a2',
    lime: '#b9dd84',
    text: '#f1f5f0',
    textMuted: '#869389',
    dark: true,
  },
]

export function isThemeId(value: unknown): value is ThemeId {
  return typeof value === 'string' && appearanceThemes.some((theme) => theme.id === value)
}

export function isIconThemeId(value: unknown): value is IconThemeId {
  return value === 'fluent' || value === 'color'
}