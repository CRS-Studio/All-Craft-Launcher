import './styles/tokens.css'
import './styles/base.css'
import { createApp } from 'vue'
import App from './App.vue'
import { installI18n } from './i18n'

installI18n()

const blockedKey = (event: KeyboardEvent): boolean => {
  const key = event.key.toLowerCase()
  const ctrl = event.ctrlKey || event.metaKey
  if (key === 'f5' || key === 'f3' || key === 'f7' || key === 'f12' || key === 'browserback' || key === 'browserforward') {
    return true
  }
  if (event.altKey && (key === 'arrowleft' || key === 'arrowright')) {
    return true
  }
  if (ctrl && ['r', 's', 'p', 'u', '+', '-', '=', '0'].includes(key)) {
    return true
  }
  if (ctrl && event.shiftKey && ['i', 'j', 'c'].includes(key)) {
    return true
  }
  return false
}

window.addEventListener('contextmenu', (event) => {
  event.preventDefault()
}, true)

window.addEventListener('keydown', (event) => {
  if (blockedKey(event)) {
    event.preventDefault()
    event.stopPropagation()
  }
}, true)

window.addEventListener('auxclick', (event) => {
  if (event.button === 1) {
    event.preventDefault()
  }
}, true)

window.addEventListener('wheel', (event) => {
  if (event.ctrlKey || event.metaKey) {
    event.preventDefault()
  }
}, { capture: true, passive: false })

window.addEventListener('dragstart', (event) => {
  event.preventDefault()
}, true)

window.addEventListener('dragover', (event) => {
  event.preventDefault()
}, true)

window.addEventListener('drop', (event) => {
  event.preventDefault()
}, true)

createApp(App).mount('#app')
