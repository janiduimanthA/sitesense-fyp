import axios from 'axios'

const api = axios.create({ baseURL: '/api' })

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
export const getGradingQueue = (instructor) =>
  api.get('/grading/sessions', { params: { instructor } }).then((r) => r.data)
export const getGradingSession = (id, instructor) =>
  api.get(`/grading/sessions/${encodeURIComponent(id)}`, { params: { instructor } }).then((r) => r.data)
export const saveGrade = (id, stationId, body) =>
  api.put(`/grading/sessions/${encodeURIComponent(id)}/stations/${encodeURIComponent(stationId)}`, body).then((r) => r.data)
export const deleteGrade = (id, stationId, instructor) =>
  api.delete(`/grading/sessions/${encodeURIComponent(id)}/stations/${encodeURIComponent(stationId)}`, { params: { instructor } })
export const getGradingStats = () => api.get('/grading/stats').then((r) => r.data)
export const LABELS_CSV_URL = '/api/grading/labels.csv'
export const getModelReport = () => api.get('/model').then((r) => r.data)

// Browser play: the game runs on this PC and streams into the page (Pixel Streaming).
export const getPlayStatus = () => api.get('/play/status').then((r) => r.data)
export const startPlay = (participantId, roomId) =>
  api.post('/play/start', { participantId, roomId }).then((r) => r.data)
export const stopPlay = () => api.post('/play/stop').then((r) => r.data)
