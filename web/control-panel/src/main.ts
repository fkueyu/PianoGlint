import { createApp } from 'vue'
import favicon from './assets/favicon.png'
import App from './App.vue'
import { initThemeMode } from '../../shared/theme-mode.js'
import '../../shared/theme.css'
import '../../shared/mast.css'
import './styles.css'

const icon = document.createElement('link')
icon.rel = 'icon'
icon.type = 'image/png'
icon.href = favicon
document.head.append(icon)

initThemeMode()
createApp(App).mount('#app')
