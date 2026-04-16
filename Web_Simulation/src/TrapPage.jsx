import React, { useState } from 'react';
import { useSimulation } from './SimulationContext';
import { Plus, Power, MousePointerClick, RefreshCw, Zap, CircuitBoard } from 'lucide-react';

const TrapPage = () => {
  const { traps, addTrapArray, triggerLimitSwitch, resetTrap, togglePower } = useSimulation();
  const [newDeviceId, setNewDeviceId] = useState('');

  const handleAdd = (e) => {
    e.preventDefault();
    const input = newDeviceId.trim();
    if (!input) return;

    if (input.includes('-')) {
      const parts = input.split('-');
      const start = parseInt(parts[0], 10);
      const end = parseInt(parts[1], 10);
      
      if (!isNaN(start) && !isNaN(end) && start <= end) {
        if (end - start > 50) {
           alert("Maksimal buat 50 perangkat sekaligus ya.");
           return;
        }
        const ids = [];
        for (let i = start; i <= end; i++) {
          ids.push(`Biotrap${i}`);
        }
        const success = addTrapArray(ids);
        if (success) setNewDeviceId('');
        else alert("Beberapa atau semua Device ID sudah ada!");
      } else {
        alert("Format rentang tidak valid! Gunakan format rentang angka, misal: 111-120");
      }
    } else {
      const num = parseInt(input, 10);
      if (!isNaN(num)) {
        const success = addTrapArray([`Biotrap${num}`]);
        if (success) setNewDeviceId('');
        else alert("Device ID sudah ada!");
      } else {
        alert("Format tidak valid! Masukkan angka saja, misal: 111");
      }
    }
  };

  return (
    <div className="fade-in" style={{ display: 'flex', flexDirection: 'column', gap: '2rem' }}>
      <header>
        <h1 style={{ display: 'flex', alignItems: 'center', gap: '0.75rem' }}>
          <CircuitBoard className="text-gradient" />
          Edge Device (Trap Modul)
        </h1>
        <p style={{ color: 'var(--text-muted)', marginTop: '0.5rem' }}>
          Simulasi perangkat jebakan tikus fisik. Atur dan mainkan trigger sensor di bawah ini.
        </p>
      </header>

      {/* Add node form */}
      <section className="glass-panel" style={{ padding: '1.5rem', display: 'flex', alignItems: 'center', gap: '1rem', flexWrap: 'wrap' }}>
        <div style={{ flex: '1', minWidth: '300px' }}>
          <h3 style={{ marginBottom: '0.5rem' }}>Tambah Perangkat Baru</h3>
          <p style={{ color: 'var(--text-muted)', fontSize: '0.85rem' }}>Masukkan Device ID untuk mendaftarkan modul Lora baru (contoh: Biotrap010).</p>
        </div>
        <form onSubmit={handleAdd} style={{ display: 'flex', gap: '0.75rem', alignItems: 'center' }}>
          <input 
            type="text" 
            className="input-base" 
            placeholder="Masukkan angka (Cth: 111 atau 111-120)" 
            value={newDeviceId}
            onChange={e => setNewDeviceId(e.target.value)}
            required
            autoFocus
          />
          <button type="submit" className="btn btn-primary">
            <Plus size={18} /> Tambah Node
          </button>
        </form>
      </section>

      {/* Grid of Nodes */}
      <section>
        <h2 style={{ marginBottom: '1.5rem', display: 'flex', alignItems: 'center', gap: '0.5rem' }}>
          Daftar Perangkat
        </h2>
        
        {traps.length === 0 ? (
          <div className="glass-panel" style={{ padding: '3rem', textAlign: 'center', color: 'var(--text-muted)' }}>
            <CircuitBoard size={48} style={{ opacity: 0.3, margin: '0 auto 1rem auto' }} />
            <p>Belum ada perangkat terdaftar.</p>
            <p style={{ fontSize: '0.85rem', marginTop: '0.5rem' }}>Silakan tambahkan perangkat baru melalui formulir di atas.</p>
          </div>
        ) : (
          <div className="trap-grid">
            {traps.map(trap => (
              <div key={trap.id} className="trap-card glass-panel fade-in">
                <div className="trap-header">
                  <h3 style={{ fontSize: '1.2rem', display: 'flex', alignItems: 'center', gap: '0.4rem' }}>
                    <Power size={16} color={trap.status === 'PERSIAPAN' ? '#f59e0b' : '#10b981'} />
                    {trap.id}
                  </h3>
                  <span className={`badge badge-${trap.status.toLowerCase()}`}>
                    {trap.status}
                  </span>
                </div>
                
                <div className="trap-stats">
                  <div className="stat-item" title="Baterai">
                    <Zap size={14} color="#facc15" /> 
                    <span>{trap.batteryPercentage.toFixed(1)}%</span>
                  </div>
                  <div className="stat-item" title="Limit Switch">
                    <MousePointerClick size={14} color="#60a5fa" />
                    <span>Switch: {trap.limitSwitch === 1 ? 'HIGH' : 'LOW'}</span>
                  </div>
                  <div className="stat-item" title="Jumlah Tertangkap">
                    <span style={{ fontSize: '1.2rem' }}>🐀</span>
                    <span>{trap.tikusTertangkap} Ekor</span>
                  </div>
                </div>

                <div className="trap-actions">
                  <button 
                    className={`btn ${trap.limitSwitch === 1 ? 'btn-primary' : 'btn-danger'}`} 
                    style={{ flex: 2 }}
                    onClick={() => triggerLimitSwitch(trap.id)}
                    disabled={trap.status === 'PERSIAPAN'}
                    title={trap.limitSwitch === 1 ? 'Simulasikan tikus mengenai tuas (Limit Switch tertekan menjadi LOW)' : 'Tarik kembali tuas jebakan (Limit Switch terlepas menjadi HIGH)'}
                  >
                    {trap.limitSwitch === 1 ? 'Tekan (Set LOW)' : 'Lepas (Set HIGH)'}
                  </button>
                  <button 
                    className="btn btn-secondary" 
                    style={{ flex: 1 }}
                    onClick={() => resetTrap(trap.id)}
                    title="Reset Switch (Tahan 5 detik)"
                  >
                    <RefreshCw size={16} /> Reset
                  </button>
                  <button 
                    className={`btn ${trap.isDead || trap.status === 'MATI' ? 'btn-primary' : 'btn-danger'}`} 
                    style={{ flex: 1 }}
                    onClick={() => togglePower(trap.id)}
                    title={trap.isDead || trap.status === 'MATI' ? "Hidupkan Alat (Power On)" : "Matikan Alat secara paksa"}
                  >
                    <Power size={16} /> {trap.isDead || trap.status === 'MATI' ? 'On' : 'Off'}
                  </button>
                </div>
              </div>
            ))}
          </div>
        )}
      </section>
    </div>
  );
};

export default TrapPage;
