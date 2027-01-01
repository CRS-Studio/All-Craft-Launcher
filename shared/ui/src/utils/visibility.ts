export function isDocumentVisible(): boolean {
  return typeof document === 'undefined' || document.visibilityState !== 'hidden'
}

export function onDocumentVisibility(handler: (visible: boolean) => void): () => void {
  if (typeof document === 'undefined') {
    return () => undefined
  }
  const listener = () => handler(isDocumentVisible())
  document.addEventListener('visibilitychange', listener)
  return () => document.removeEventListener('visibilitychange', listener)
}