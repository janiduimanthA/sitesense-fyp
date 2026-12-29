import { createContext, useContext } from 'react'

/** { user: { username, role } | null, setupNeeded, login, setup, logout } */
export const AuthContext = createContext(null)
export const useAuth = () => useContext(AuthContext)
