import axios from 'axios'

const api = axios.create({ baseURL: '/api' })

let loggedOut = null
/** Calls the listener when the backend no longer accepts the login. Returns a function that stops it. */
export function onLoggedOut(listener) {
  loggedOut = listener
  return () => {
    loggedOut = null
  }
}
api.interceptors.response.use(undefined, (error) => {
  if (error?.response?.status === 401) loggedOut?.()
  return Promise.reject(error)
})

// Login. Each call to getMe also renews the XSRF-TOKEN cookie that axios sends back with every change.
export const getMe = () => api.get('/auth/me').then((r) => r.data)
export const login = async (username, password) => {
  await getMe()
  await api.post('/auth/login', new URLSearchParams({ username, password }))
}
export const logout = () => api.post('/auth/logout')
export const setupFirstAccount = (username, password) => api.post('/auth/setup', { username, password })
export const getAccounts = () => api.get('/accounts').then((r) => r.data)
export const createAccount = (body) => api.post('/accounts', body).then((r) => r.data)
export const setAccountPassword = (username, password) =>
  api.put(`/accounts/${encodeURIComponent(username)}/password`, { password })
export const deleteAccount = (username) => api.delete(`/accounts/${encodeURIComponent(username)}`)

export const getSessions = (params) => api.get('/sessions', { params }).then((r) => r.data)
export const getSession = (id) => api.get(`/sessions/${encodeURIComponent(id)}`).then((r) => r.data)
export const getFilters = () => api.get('/filters').then((r) => r.data)
export const getStatus = () => api.get('/status').then((r) => r.data)
export const importSessions = (gradeMissing) =>
  api.post('/import', null, { params: { gradeMissing } }).then((r) => r.data)
export const gradeSession = (id) =>
  api.post(`/sessions/${encodeURIComponent(id)}/ml-grade`).then((r) => r.data)

/** The server's error text, or a plain fallback (e.g. when the backend is not running). */
export function errorText(error) {
  const data = error?.response?.data
  if (data?.detail) return data.detail
  if (data?.message) return data.message
  if (error?.response) return `Server error ${error.response.status}`
  return 'Cannot reach the backend. Is Spring Boot running on port 8080?'
}

// Instructor grading (blind: no rule or ML grades in these responses).
export const getGradingQueue = () => api.get('/grading/sessions').then((r) => r.data)
export const getGradingSession = (id) =>
  api.get(`/grading/sessions/${encodeURIComponent(id)}`).then((r) => r.data)
export const saveGrade = (id, stationId, body) =>
  api.put(`/grading/sessions/${encodeURIComponent(id)}/stations/${encodeURIComponent(stationId)}`, body).then((r) => r.data)
export const deleteGrade = (id, stationId) =>
  api.delete(`/grading/sessions/${encodeURIComponent(id)}/stations/${encodeURIComponent(stationId)}`)
export const getGradingStats = () => api.get('/grading/stats').then((r) => r.data)
export const LABELS_CSV_URL = '/api/grading/labels.csv'
export const getModelReport = () => api.get('/model').then((r) => r.data)

// Browser play: the game runs on this PC and streams into the page (Pixel Streaming).
export const getPlayStatus = () => api.get('/play/status').then((r) => r.data)
export const startPlay = (participantId, roomId) =>
  api.post('/play/start', { participantId, roomId }).then((r) => r.data)
export const stopPlay = () => api.post('/play/stop').then((r) => r.data)
