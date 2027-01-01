function trimSlash(value: string): string {
  return value.replace(/\/+$/, '')
}

export const officialSiteUrl = trimSlash(String(import.meta.env.VITE_ACL_SITE_URL ?? 'https://aclmc.com'))
export const officialDownloadUrl = `${officialSiteUrl}/download`
export const feedbackUrl = String(
  import.meta.env.VITE_ACL_FEEDBACK_URL ?? 'https://github.com/CRS-Studio/All-Craft-Launcher/issues',
)
