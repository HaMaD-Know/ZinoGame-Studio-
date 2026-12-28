import { createRoot } from 'react-dom/client'
import { goOffline } from './shell'
import { App } from './ui/App'
import './style.css'
createRoot(document.getElementById('root')!).render(<App />)
goOffline()
