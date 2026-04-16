import React from 'react';
import { BrowserRouter, Routes, Route, NavLink } from 'react-router-dom';
import { Activity, Radio } from 'lucide-react';
import { SimulationProvider } from './SimulationContext';
import ReceiverPage from './ReceiverPage';
import TrapPage from './TrapPage';

function App() {
  return (
    <SimulationProvider>
      <BrowserRouter>
        <div className="app-container">
          <aside className="sidebar">
            <div>
              <h2 className="text-gradient" style={{ marginBottom: '0.2rem' }}>BIOTRAP V2</h2>
              <p className="mono-text" style={{ fontSize: '0.8rem', color: 'var(--text-muted)' }}>Simulasi Web Module</p>
            </div>
            
            <nav className="nav-links">
              <NavLink to="/" className={({isActive}) => isActive ? "nav-item active" : "nav-item"}>
                <Radio size={20} />
                <span>Modul Receiver</span>
              </NavLink>
              <NavLink to="/trap" className={({isActive}) => isActive ? "nav-item active" : "nav-item"}>
                <Activity size={20} />
                <span>Modul Trap</span>
              </NavLink>
            </nav>
            
            <div style={{ marginTop: 'auto', fontSize: '0.75rem', color: 'var(--text-muted)' }}>
              &copy; 2026 Gilang Chandra
            </div>
          </aside>
          
          <main className="main-content">
            <Routes>
              <Route path="/" element={<ReceiverPage />} />
              <Route path="/trap" element={<TrapPage />} />
            </Routes>
          </main>
        </div>
      </BrowserRouter>
    </SimulationProvider>
  );
}

export default App;
