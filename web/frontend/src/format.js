export const fmtDate = (iso) => (iso ? new Date(iso).toLocaleString() : '-')
export const fmtNum = (n, digits = 1) => (n === null || n === undefined ? '-' : Number(n).toFixed(digits))
export const fmtPct = (n) => (n === null || n === undefined ? '-' : `${Math.round(n * 100)}%`)
export const fmtSec = (s) => {
  if (s === null || s === undefined) return '-'
  const m = Math.floor(s / 60)
  return m ? `${m}m ${Math.round(s % 60)}s` : `${s.toFixed(1)}s`
}

/** "FallingObject" -> "Falling object", "VerifiedHit" -> "Verified hit". */
export const words = (s) =>
  s ? s.replace(/([a-z])([A-Z])/g, '$1 $2').replace(/^./, (c) => c.toUpperCase()).replace(/ ([A-Z])/g, (m) => m.toLowerCase()) : '-'

const GOOD = ['VerifiedHit', 'CorrectRejection']
const MIXED = ['MisclassifiedHit', 'UnsupportedHit']
export const outcomeTone = (o) => (GOOD.includes(o) ? 'good' : MIXED.includes(o) ? 'mixed' : o ? 'bad' : 'none')
