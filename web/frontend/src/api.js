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
