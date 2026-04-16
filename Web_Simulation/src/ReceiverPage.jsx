import React, { useEffect, useRef } from 'react';
import { useSimulation } from './SimulationContext';
import { Server, Database, ActivitySquare } from 'lucide-react';

const ReceiverPage = () => {
  const { logs, firebaseQueue, traps } = useSimulation();
  const terminalEndRef = useRef(null);

  // Auto-scroll terminal
  useEffect(() => {
    if (terminalEndRef.current) {
      terminalEndRef.current.scrollIntoView({ behavior: "smooth" });
    }
  }, [logs]);

  return (
    <div className="fade-in" style={{ display: 'flex', flexDirection: 'column', gap: '1.5rem', height: 'calc(100vh - 4rem)' }}>
      <header>
        <h1 style={{ display: 'flex', alignItems: 'center', gap: '0.75rem' }}>
          <Server className="text-gradient" />
          Mako Pusat (Receiver Modul)
        </h1>
        <p style={{ color: 'var(--text-muted)', marginTop: '0.5rem' }}>
          Simulasi terminal pusat. Menerima data LoRa dan mengirimkannya ke Firebase.
        </p>
      </header>

      <div style={{ display: 'grid', gridTemplateColumns: 'minmax(0, 1.8fr) minmax(0, 1fr)', gap: '1.5rem', flex: 1, minHeight: 0 }}>
        
        {/* Serial Monitor (Left / Center Pane) */}
        <section className="glass-panel" style={{ padding: '0', overflow: 'hidden', display: 'flex', flexDirection: 'column' }}>
          <div style={{ padding: '1rem', borderBottom: '1px solid var(--border)', background: 'rgba(0,0,0,0.3)', display: 'flex', justifyContent: 'space-between' }}>
            <span className="mono-text" style={{ fontSize: '0.9rem', color: '#a5b4fc' }}>SERIAL_MONITOR: /dev/ttyUSB0 (115200)</span>
            <span className="mono-text" style={{ fontSize: '0.8rem', color: 'var(--text-muted)' }}>Status: Guru Siap</span>
          </div>
          <div className="terminal" style={{ flex: 1, height: 'auto', margin: 0, border: 'none' }}>
            <div className="terminal-line debug">=== Module1_Receiver boot ===</div>
            <div className="terminal-line debug">Mendaftarkan opsi jaringan WiFi Multi...</div>
            <div className="terminal-line guru">=== WiFi Terhubung ke: AGRA ===</div>
            <div className="terminal-line guru">IP Address: 192.168.1.100</div>
            <div className="terminal-line debug">{"-> Menyinkronkan jam dengan satelit NTP..."}</div>
            <div className="terminal-line guru">Guru siap</div>
            
            {logs.map((log, index) => (
              <div key={index} className={`terminal-line ${log.type}`}>
                [{log.time}] {log.message}
              </div>
            ))}
            <div ref={terminalEndRef} />
          </div>
        </section>

        {/* Right Sidebar Stack */}
        <div style={{ display: 'flex', flexDirection: 'column', gap: '1.5rem', overflowY: 'auto', paddingRight: '0.5rem', minHeight: 0 }}>
          
          {/* Node Dashboard */}
          <section className="glass-panel" style={{ padding: '1.5rem', flexShrink: 0 }}>
            <h3 style={{ display: 'flex', alignItems: 'center', gap: '0.5rem', marginBottom: '1.5rem' }}>
              <ActivitySquare size={20} color="#10b981" />
              Node Aktif Terdeteksi
            </h3>
            
            {traps.length === 0 ? (
              <p style={{ color: 'var(--text-muted)', fontSize: '0.9rem', fontStyle: 'italic' }}>Belum ada node yang mendaftar.</p>
            ) : (
              <div style={{ display: 'flex', flexDirection: 'column', gap: '1rem' }}>
                {traps.map(trap => (
                  <div key={trap.id} style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', padding: '0.75rem', background: 'rgba(0,0,0,0.2)', borderRadius: '8px' }}>
                    <div>
                      <div style={{ fontWeight: '500' }}>{trap.id}</div>
                      <div className="mono-text" style={{ fontSize: '0.75rem', color: 'var(--text-muted)' }}>
                        Last Update: {trap.lastSeen ? new Date(trap.lastSeen).toLocaleTimeString() : '-'}
                      </div>
                    </div>
                    <div>
                      <span className={`badge badge-${trap.status.toLowerCase()}`}>{trap.status}</span>
                    </div>
                  </div>
                ))}
              </div>
            )}
          </section>

          {/* Firebase Queue */}
          <section className="glass-panel" style={{ padding: '1.5rem', flex: 1, display: 'flex', flexDirection: 'column', minHeight: 0 }}>
            <h3 style={{ display: 'flex', alignItems: 'center', gap: '0.5rem', marginBottom: '1.5rem', flexShrink: 0 }}>
              <Database size={20} color="#f59e0b" />
              Riwayat Antrean Firestore
            </h3>
            
            <div style={{ overflowY: 'auto' }}>
              <table className="data-table">
                <thead>
                  <tr>
                    <th>WAKTU</th>
                    <th>NODE ID</th>
                    <th>STATUS</th>
                    <th>SEQ</th>
                    <th>TK</th>
                  </tr>
                </thead>
                <tbody>
                  {firebaseQueue.length === 0 ? (
                    <tr>
                      <td colSpan="5" style={{ textAlign: 'center', color: 'var(--text-muted)', padding: '2rem 0' }}>Tidak ada data terekam.</td>
                    </tr>
                  ) : (
                    firebaseQueue.slice().reverse().map((data) => (
                      <tr key={data.id}>
                        <td className="mono-text" style={{ fontSize: '0.8rem' }}>{new Date(data.uploadTime).toLocaleTimeString()}</td>
                        <td style={{ fontWeight: '500' }}>{data.deviceId}</td>
                        <td><span className={`badge badge-${data.trapStatus.toLowerCase()}`}>{data.trapStatus}</span></td>
                        <td className="mono-text">#{data.seqNum}</td>
                        <td>{data.tikusTertangkap}</td>
                      </tr>
                    ))
                  )}
                </tbody>
              </table>
            </div>
          </section>
        </div>
      </div>
    </div>
  );
};

export default ReceiverPage;
