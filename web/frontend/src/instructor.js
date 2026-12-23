import { useState } from 'react'

const KEY = 'sitesense.instructorId'

/** The instructor ID typed on the grading page, remembered in this browser. */
export function useInstructor() {
  const [instructor, setInstructorState] = useState(() => localStorage.getItem(KEY) ?? '')
  const setInstructor = (value) => {
    setInstructorState(value)
    localStorage.setItem(KEY, value)
  }
  return [instructor, setInstructor]
}
