const REVEAL_DURATION_MS = 330
const REVEAL_STAGGER_MS = 30
const REVEAL_MAX_STAGGER_INDEX = 12
const REVEAL_START_SCALE = 0.96
const REVEAL_OFFSET_Y = 14
const REVEAL_EASING = 'cubic-bezier(0.33, 1, 0.68, 1)'

export interface StaggerRevealOptions {
  fromAbove?: boolean
  offsetY?: number
  durationMs?: number
  staggerMs?: number
  maxStaggerIndex?: number
  startScale?: number
}

export function playStaggerReveal(targets: Element[], options: StaggerRevealOptions = {}): void {
  if (targets.length === 0 || typeof window === 'undefined') {
    return
  }
  // Hidden or unfocused WebView windows pause animations; starting a reveal there
  // can leave rows stuck at opacity 0 until the window gets focus again.
  if (document.visibilityState !== 'visible' || !document.hasFocus()) {
    return
  }
  const shell = document.querySelector('.app-shell')
  if (shell?.getAttribute('data-motion') === 'off') {
    return
  }
  const fromAbove = options.fromAbove === true
  const offsetY = options.offsetY ?? (fromAbove ? -18 : REVEAL_OFFSET_Y)
  const durationMs = options.durationMs ?? REVEAL_DURATION_MS
  const staggerMs = options.staggerMs ?? REVEAL_STAGGER_MS
  const maxStaggerIndex = options.maxStaggerIndex ?? REVEAL_MAX_STAGGER_INDEX
  const startScale = options.startScale ?? REVEAL_START_SCALE
  targets.forEach((target, index) => {
    if (!(target instanceof HTMLElement)) {
      return
    }
    for (const animation of target.getAnimations()) {
      if (animation.id === 'acl-list-reveal') {
        animation.cancel()
      }
    }
    const delay = Math.min(index, maxStaggerIndex) * staggerMs
    const animation = target.animate(
      [
        { opacity: 0, transform: `translateY(${offsetY}px) scale(${startScale})` },
        { opacity: 1, transform: 'translateY(0) scale(1)' },
      ],
      {
        duration: durationMs,
        delay,
        easing: REVEAL_EASING,
        fill: 'backwards',
      },
    )
    animation.id = 'acl-list-reveal'
  })
}

export function playPanelReveal(target: Element | null | undefined, options: StaggerRevealOptions = {}): void {
  if (!target) {
    return
  }
  playStaggerReveal([target], {
    fromAbove: true,
    offsetY: 16,
    durationMs: 260,
    maxStaggerIndex: 0,
    startScale: 0.992,
    ...options,
  })
}
