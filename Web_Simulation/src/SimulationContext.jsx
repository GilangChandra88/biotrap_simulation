import React, { createContext, useContext, useState, useEffect, useRef } from 'react';
import { db } from './firebase';
import { doc, setDoc } from 'firebase/firestore';

const SimulationContext = createContext();

export const useSimulation = () => useContext(SimulationContext);

export const SimulationProvider = ({ children }) => {
  const [traps, setTraps] = useState([]);
  const [logs, setLogs] = useState([]);
  const [firebaseQueue, setFirebaseQueue] = useState([]);
  const [isPolling, setIsPolling] = useState(false);
  const fbQueueRef = useRef(0);
  const lastCurhatRef = useRef(Date.now());
  const trapsRef = useRef([]);
  const isPollingRef = useRef(false);
  const envRef = useRef({ internetDrop: false, loraInterference: false, tick: 0 });
  const offlineQueueRef = useRef([]);

  useEffect(() => {
    fbQueueRef.current = firebaseQueue.length;
  }, [firebaseQueue]);

  useEffect(() => {
    trapsRef.current = traps;
    isPollingRef.current = isPolling;
  }, [traps, isPolling]);

  // Helper to add log
  const addLog = (message, type = 'debug') => {
    setLogs(prev => [...prev, { time: new Date().toLocaleTimeString(), message, type }]);
  };

  // 1. Trap Functions
  const addTrapArray = (deviceIds) => {
    // 1. Validasi sinkron penuh melalui trapsRef
    const validIds = deviceIds.filter(id => !trapsRef.current.some(t => t.id === id));
    if (validIds.length === 0) return false;

    // 2. Buat objek data perangkat berstatus MATI
    const newTraps = validIds.map(deviceId => ({
        id: deviceId,
        status: 'MATI',
        seqNum: 1,
        limitSwitch: 1, 
        tikusTertangkap: 0,
        batteryPercentage: 95 + Math.random() * 5, 
        baseSignal: 70 + Math.random() * 20, 
        macetTimer: null,
        lastSeen: null,
        lastPolled: Date.now(),
        hasPendingData: false, 
        active: false,
        isDead: true,
        pollAttempts: 0,
        missedSessions: 0,
        deadUntil: Infinity
    }));

    // 3. Segera inject ke Ref untuk mencegah eksploitasi multi-click StrictMode
    newTraps.forEach(t => trapsRef.current.push(t));
    
    // 4. Perbarui state visual tanpa melampirkan side-effect
    setTraps(prev => {
       const renderValid = newTraps.filter(nt => !prev.some(t => t.id === nt.id));
       return [...prev, ...renderValid];
    });

    // 5. Jadwalkan simulasi booting secara "Berjalan Kaki" (sekuensial murni)
    let akumulasiWaktuBerjalan = 0;
    
    validIds.forEach((deviceId) => {
        // Operator butuh waktu antara 2 hingga 8 detik untuk berjalan/memasang tiap perangkat dari perangkat sebelumnya
        const waktuJalanOperator = 2000 + Math.random() * 6000; 
        akumulasiWaktuBerjalan += waktuJalanOperator;

        setTimeout(() => {
           addLog(`🔌 [MODUL] === Module2_Trap boot === (${deviceId}) (Dihidupkan pak teknisi)`, 'debug');
           addLog(`📢 [MODUL] ${deviceId} mengirim paket HELLO...`, "debug");
           setTraps(curr => curr.map(old => old.id === deviceId ? { ...old, status: 'PERSIAPAN', limitSwitch: 1, hasPendingData: false, isDead: false, active: true } : old));
           
           setTimeout(() => {
              addLog(`✅ [GURU] Terima pendaftaran (HELLO) dari: ${deviceId}`, "guru");
              setTraps(curr => curr.map(old => old.id === deviceId ? { ...old, status: 'SIAP', lastSeen: Date.now(), lastPolled: Date.now(), active: true, missedSessions: 0 } : old));
           }, 1500); 
        }, akumulasiWaktuBerjalan);
    });

    return true;
  };

  const togglePower = (deviceId) => {
    setTraps(prev => prev.map(t => {
       if (t.id === deviceId) {
           if (t.isDead || t.status === 'MATI') {
               // Menghidupkan Module
               addLog(`🔌 [MODUL] === Module2_Trap boot === (${t.id})`, "debug");
               addLog(`📢 [MODUL] ${t.id} restart (Power On manual) dan mengirim paket HELLO...`, "debug");
               
               setTimeout(() => {
                  addLog(`✅ [GURU] Terima pendaftaran ulang (HELLO) dari: ${t.id}`, "guru");
                  setTraps(curr => curr.map(old => old.id === t.id ? { ...old, status: 'SIAP', lastSeen: Date.now(), lastPolled: Date.now(), active: true, missedSessions: 0 } : old));
               }, 1500);

               return { ...t, isDead: false, deadUntil: 0, status: 'PERSIAPAN', limitSwitch: 1, hasPendingData: false, active: true, pollAttempts: 0, missedSessions: 0 };
           } else {
               // Mematikan Module
               addLog(`🔴 [SISTEM] Daya alat ${t.id} dicabut paksa oleh pengguna!`, "error");
               return { ...t, isDead: true, deadUntil: Infinity, status: 'MATI', active: false, hasPendingData: false };
           }
       }
       return t;
    }));
  };

  const triggerLimitSwitch = (deviceId) => {
    const target = trapsRef.current.find(t => t.id === deviceId);
    if (!target || target.status === 'PERSIAPAN') return;

    if (target.limitSwitch === 1) { // Ditekan dari HIGH ke LOW
      if (target.status === 'SIAP') {
        addLog(`🙋 [KELAS] Murid ${deviceId} Tiba-Tiba MENGANGKAT TANGAN!`, 'guru');
        addLog(`🔔 [PIKIRAN GURU] OKE, saya beri jalur ekspres! Menjadwalkan kuras-instan untuk ${deviceId}.`, 'guru');
        
        setTraps(prev => prev.map(t => {
          if (t.id === deviceId) {
            return { 
              ...t, 
              status: 'TERTANGKAP', 
              limitSwitch: 0, 
              tikusTertangkap: t.tikusTertangkap + 1,
              hasPendingData: true,
              macetTimer: Date.now()
            };
          }
          return t;
        }));
      } else {
        addLog(`🔧 [KELAS] Switch ${deviceId} ditarik paksa ke LOW.`, 'debug');
        setTraps(prev => prev.map(t => t.id === deviceId ? { ...t, limitSwitch: 0, hasPendingData: true } : t));
      }
    } else { // Dilepas dari LOW ke HIGH
      addLog(`🔧 [KELAS] Switch ${deviceId} ditarik kembali ke HIGH. Menunggu 5 detik untuk Reset...`, 'debug');
      setTraps(prev => prev.map(t => t.id === deviceId ? { ...t, limitSwitch: 1, hasPendingData: true } : t));
      
      // Logic Reset Otomatis: Jika ditahan HIGH selama 5 detik, Trap kembali menjadi SIAP
      setTimeout(() => {
        setTraps(currentTraps => {
          const currentTrap = currentTraps.find(t => t.id === deviceId);
          // Hanya reset jika kondisinya masih HIGH setelah 5 detik, dan statusnya Tertangkap/Macet
          if (currentTrap && currentTrap.limitSwitch === 1 && (currentTrap.status === 'TERTANGKAP' || currentTrap.status === 'MACET')) {
            addLog(`✅ [KELAS] Switch HIGH selama 5 detik tercapai! Murid ${deviceId} otomatis DI-RESET ke SIAP.`, 'guru');
            return currentTraps.map(t => {
              if (t.id === deviceId) {
                return { ...t, status: 'SIAP', macetTimer: null, hasPendingData: true };
              }
              return t;
            });
          }
          return currentTraps;
        });
      }, 5000);
    }
  };

  const resetTrap = (deviceId) => {
    setTraps(prev => prev.map(t => {
      if (t.id === deviceId) {
        return { ...t, status: 'SIAP', limitSwitch: 1, macetTimer: null, hasPendingData: true };
      }
      return t;
    }));
  };

  // 2. Receiver Polling Logic (Simulated Loop)
  useEffect(() => {
    if (window._simInterval) clearInterval(window._simInterval);
    
    const interval = setInterval(() => {
      // Macet logic check (Trap-side simulation)
      setTraps(prev => prev.map(t => {
        let newStatus = t.status;
        let pending = t.hasPendingData;
        let newMacetTimer = t.macetTimer;

        if (t.status === 'TERTANGKAP' && t.macetTimer && (Date.now() - t.macetTimer) > 10000) {
          newStatus = 'MACET';
          pending = true;
          newMacetTimer = null;
        }

        const newBattery = Math.max(0, t.batteryPercentage - 0.05);

        return { ...t, status: newStatus, hasPendingData: pending, macetTimer: newMacetTimer, batteryPercentage: newBattery };
      }));

      // Receiver Polling Logic (Using Refs to avoid StrictMode double-fire side effects)
      if (isPollingRef.current) return;
      isPollingRef.current = true; // Langsung Lock secara Synchronous!

      envRef.current.tick++;
      const prevTraps = trapsRef.current;

      // Gangguan Lingkungan Acak (Diundi setiap 15 detik = setiap 3 tick)
      if (envRef.current.tick % 3 === 0) {
        if (Math.random() < 0.15) { // 15% chance
           envRef.current.internetDrop = !envRef.current.internetDrop;
           if (envRef.current.internetDrop) addLog("🌩️ [SISTEM] Koneksi WiFi memburuk/terputus! Gagal koneksi ke Firebase.", "error");
           else {
               addLog("🌤️ [SISTEM] Koneksi WiFi kembali pulih.", "guru");
               if (offlineQueueRef.current.length > 0) {
                   addLog(`☁️ [SISTEM] Mengurutkan dan menguras ${offlineQueueRef.current.length} data offline ke Firebase...`, 'guru');
               }
           }
        }
        if (Math.random() < 0.15) { // 15% chance
           envRef.current.loraInterference = !envRef.current.loraInterference;
           if (envRef.current.loraInterference) addLog("🌧️ [SISTEM] Gangguan cuaca! Sinyal LoRa memburuk.", "error");
           else addLog("🌤️ [SISTEM] Udara kembali stabil, sinyal LoRa jernih.", "guru");
        }
        
        // Skenario Badai Brutal Khusus (0.3% chance tiap 15s = ~1 kali per jam) - Membuat SATU modul mati selama 5-15 menit
        if (Math.random() < 0.003 && prevTraps.length > 0) {
           // Pilih perangkat yang sehat DAN belum pernah kena badai dalam 1 jam terakhir
           const vulnerableTraps = prevTraps.filter(t => !t.isDead && (!t.lastBadaiHit || (Date.now() - t.lastBadaiHit > 3600000)));
           if (vulnerableTraps.length > 0) {
               const target = vulnerableTraps[Math.floor(Math.random() * vulnerableTraps.length)];
               const deadMins = Math.floor(Math.random() * 11) + 5; // 5 to 15 menit
               addLog(`⛈️ [SKENARIO BADAI] Petir menyambar modul ${target.id}! Perangkat ini MATI TOTAL selama ±${deadMins} menit ke depan.`, 'error');
               setTraps(curr => curr.map(t => t.id === target.id ? { ...t, isDead: true, deadUntil: Date.now() + (deadMins * 60000), lastBadaiHit: Date.now() } : t));
           }
        }
      }

      // Mengecek modul MATI yang sudah saatnya BANGKIT kembali pasca Badai
      prevTraps.filter(t => t.isDead && Date.now() > t.deadUntil).forEach(rt => {
           addLog(`🔌 [MODUL] === Module2_Trap boot === (${rt.id})`, "debug");
           addLog(`📢 [MODUL] ${rt.id} hidup kembali pasca badai, mengirim paket HELLO...`, "debug");
           setTraps(curr => curr.map(t => t.id === rt.id ? { ...t, isDead: false, status: 'PERSIAPAN', limitSwitch: 1, hasPendingData: false } : t));
           
           setTimeout(() => {
               addLog(`✅ [GURU] Terima pendaftaran ulang (HELLO) pasca badai dari: ${rt.id}`, "guru");
               setTraps(curr => curr.map(t => t.id === rt.id ? { ...t, status: 'SIAP', lastSeen: Date.now(), lastPolled: Date.now(), active: true, missedSessions: 0 } : t));
           }, 2000);
      });
      const now = Date.now();
      
      // Auto-Restart: Mengecek modul DROPOUT yang sudah diabaikan selama lebih dari 5 menit
      prevTraps.filter(t => t.status === 'DROPOUT' && !t.isDead && (now - t.lastPolled) > 300000).forEach(rt => {
           addLog(`🔌 [MODUL] === Module2_Trap Watchdog Auto-Restart === (${rt.id})`, "debug");
           addLog(`📢 [MODUL] ${rt.id} me-restart mandiri karena terisolasi >5 Menit, mengirim paket HELLO...`, "debug");
           setTraps(curr => curr.map(t => t.id === rt.id ? { ...t, status: 'PERSIAPAN', limitSwitch: 1, hasPendingData: false } : t));
           
           setTimeout(() => {
               addLog(`✅ [GURU] Terima pendaftaran ulang (HELLO) auto-restart dari: ${rt.id}`, "guru");
               setTraps(curr => curr.map(t => t.id === rt.id ? { ...t, status: 'SIAP', lastSeen: Date.now(), lastPolled: Date.now(), active: true, missedSessions: 0 } : t));
           }, 2000);
      });

      // Hitung beban kerja nyata (jumlah trap yang sedang ngantre ditarik datanya)
      const totalBebanKerja = prevTraps.filter(t => t.hasPendingData).length;

      let dynamicInterval = 120000;
      let moodGuru = "Lagi Nganggur, ngopi santai ☕";
      
      if (totalBebanKerja >= 10) { dynamicInterval = 300000; moodGuru = "Sibuk Berat! Memproses banyak hal 🥵"; }
      else if (totalBebanKerja >= 5) { dynamicInterval = 240000; moodGuru = "Lumayan repot narik data 💻"; }
      else if (totalBebanKerja > 0) { dynamicInterval = 180000; moodGuru = "Ada beberapa kerjaan normal 📝"; }

      const pendingTrap = prevTraps.find(t => t.hasPendingData && t.active !== false && t.status !== 'PERSIAPAN');
      const routineTrap = prevTraps.find(t => t.active !== false && t.status !== 'PERSIAPAN' && t.lastPolled && (now - t.lastPolled) > dynamicInterval);
      const patrolTrap = prevTraps.find(t => t.active !== false && ['TERTANGKAP', 'MACET'].includes(t.status) && t.lastPolled && (now - t.lastPolled) > 30000);
      const isengTrap = prevTraps.find(t => t.active === false && t.missedSessions > 0 && t.missedSessions < 3 && t.lastPolled && (now - t.lastPolled) > 30000);

      let targetTrap = null;
      let pollType = '';

      if (pendingTrap) {
          targetTrap = pendingTrap; pollType = 'PENDING';
      } else if (routineTrap) {
          targetTrap = routineTrap; pollType = 'ROUTINE';
      } else if (patrolTrap) {
          targetTrap = patrolTrap; pollType = 'PATROL';
      } else if (isengTrap) {
          targetTrap = isengTrap; pollType = 'ISENG';
      }

      if (targetTrap) {
         setIsPolling(true);
         if (pollType === 'PENDING') {
             addLog(`🚨 [PIKIRAN GURU] Menguras data mendesak milik murid ${targetTrap.id}!`, 'guru');
         } else if (pollType === 'ROUTINE') {
             addLog(`🗓️ [PIKIRAN GURU] Sudah waktunya absen rutin. Saat ini memanggil murid ${targetTrap.id}.`, 'guru');
         } else if (pollType === 'PATROL') {
             addLog(`👀 [PIKIRAN GURU] Mumpung lagi ada waktu luang, mari lakukan Patroli Cepat...`, 'guru');
             addLog(`-> Memantau kondisi ${targetTrap.status} pada murid (${targetTrap.id}) secara berkala.`, 'guru');
         } else if (pollType === 'ISENG') {
             addLog(`🕵️ [PIKIRAN GURU] Mumpung nganggur... Coba periksa iseng si murid Alpha (${targetTrap.id}) siapa tau udah sadar.`, 'guru');
         }

         setTimeout(() => {
            const runAttempt = (attemptNum) => {
               const isDead = targetTrap.isDead;
               const isInterference = envRef.current.loraInterference && Math.random() < 0.7;
               
               if (isDead || isInterference) {
                   if (attemptNum < 3) {
                       addLog(`❌ [GURU] Time-out! Packet lost / tidak ada balasan dari ${targetTrap.id}.`, "error");
                       addLog(`🔁 [PIKIRAN GURU] ${targetTrap.id} belum menjawab (Percobaan ${attemptNum}). Memanggil ulang...`, "guru");
                       setTimeout(() => runAttempt(attemptNum + 1), 500);
                   } else {
                       // Gagal total setelah 3 percobaan di sesi yang sama
                       addLog(`⚠️ [PIKIRAN GURU] Duh, si ${targetTrap.id} tidak merespons setelah dipanggil 3 kali penuh.`, "guru");
                       setTraps(current => current.map(t => {
                           if (t.id === targetTrap.id) {
                               const missCount = (t.missedSessions || 0) + 1;
                               if (missCount >= 3) {
                                   addLog(`❌ [PIKIRAN GURU] ${targetTrap.id} bolos ${missCount} kali. SAYA DROP-OUT DARI KELAS!`, "error");
                                   return { ...t, status: 'DROPOUT', active: false, missedSessions: missCount, hasPendingData: false, lastPolled: Date.now(), pollAttempts: 0 };
                               } else {
                                   addLog(`📋 [PIKIRAN GURU] Catat Alpha ke-${missCount} untuknya. Ganti fokus ke murid lain dulu.`, "error");
                                   return { ...t, active: false, missedSessions: missCount, hasPendingData: false, lastPolled: Date.now(), pollAttempts: 0 };
                               }
                           }
                           return t;
                       }));
                       setIsPolling(false);
                   }
               } else {
                   // Sukses menerima sinyal
                   const rangeVal = targetTrap.status === 'TERTANGKAP' || targetTrap.status === 'MACET'
                      ? Math.floor(20 + Math.random() * 15)
                      : Math.floor(180 + Math.random() * 5);

                   const payload = {
                      deviceId: targetTrap.id,
                      seqNum: targetTrap.seqNum,
                      trapStatus: targetTrap.status,
                      limitSwitch: targetTrap.limitSwitch,
                      tikusTertangkap: targetTrap.tikusTertangkap,
                      batteryPercentage: targetTrap.batteryPercentage,
                      rangeSensor: rangeVal,
                      baseSignal: targetTrap.baseSignal,
                   };
                   
                   addLog(`===================================`, 'debug');
                   addLog(`--- Terima Data Node ${targetTrap.id} ---`, 'debug');
                   addLog(`Device         : ${payload.deviceId}`, 'debug');
                   addLog(`TrapStatus     : ${payload.trapStatus}`, 'debug');
                   addLog(`Battery        : ${payload.batteryPercentage.toFixed(1)}%`, 'debug');
                   addLog(`RangeSensor    : ${payload.rangeSensor} mm`, 'debug');
                   addLog(`===================================`, 'debug');
                   
                   enqueueFirebase(payload);

                   setTraps(current => current.map(t => {
                     if(t.id === targetTrap.id) return { ...t, hasPendingData: false, seqNum: t.seqNum + 1, lastSeen: Date.now(), lastPolled: Date.now(), pollAttempts: 0, active: true, missedSessions: 0 };
                     return t;
                   }));
                   setIsPolling(false);
               }
            };
            
            runAttempt(1);
         }, 1500);

      } else {
           isPollingRef.current = false; // Langsung Release karena tidak ada antrean Poll!
           if ((now - lastCurhatRef.current) > 15000 && prevTraps.length > 0) {
              lastCurhatRef.current = now;
              
              // 1. Kumpulkan status log berdasarkan perhitungan c++ Module 1
              const sArray = [];
              let bolosCountReal = 0;
              
              prevTraps.forEach((t) => {
                 if (t.missedSessions > 0 && t.missedSessions < 3) bolosCountReal++;
                 
                 let tlObj = { id: t.id, status: t.status, tl: 0, badge: '' };
                 
                 if (t.missedSessions >= 3 || t.status === 'DROPOUT' || t.status === 'MATI') {
                     tlObj.tl = 999999;
                     tlObj.badge = "❌ DO/Mati";
                 } else if (t.hasPendingData) {
                     tlObj.tl = 0;
                     tlObj.badge = "🔥 Kuras";
                 } else if (t.active === false && t.missedSessions > 0) {
                     const diff = now - t.lastPolled;
                     tlObj.tl = (diff > 30000) ? 0 : Math.floor((30000 - diff) / 1000);
                     tlObj.badge = "🔴 Bandel " + t.missedSessions;
                 } else {
                     const myInterval = (t.status === 'TERTANGKAP' || t.status === 'MACET') ? 30000 : dynamicInterval;
                     let badge = "🟢 Disiplin";
                     if (t.status !== 'SIAP' && t.status !== 'PERSIAPAN') badge = "👀 Waspada";
                     
                     const compInterval = (myInterval > 5000) ? (myInterval - 5000) : 1000;
                     const diffSeen = now - (t.lastSeen || now);
                     const tlSeen = (diffSeen > myInterval) ? 0 : Math.floor((myInterval - diffSeen) / 1000);
                     
                     const diffPolled = now - t.lastPolled;
                     const tlPolled = (diffPolled > compInterval) ? 0 : Math.floor((compInterval - diffPolled) / 1000);
                     
                     tlObj.tl = Math.max(tlSeen, tlPolled);
                     tlObj.badge = badge;
                 }
                 sArray.push(tlObj);
              });

              // 2. Sort By TL ASC (Bubble Sort in C++, native JS sort here)
              sArray.sort((a, b) => a.tl - b.tl);

              // 3. Print Logs
              addLog(`-------------------------------------------`, 'guru');
              addLog(`🧠 [PIKIRAN GURU SECARA BERKALA]`, 'guru');
              addLog(`   Mood Saat Ini      : ${moodGuru}`, 'guru');
              addLog(`   Antrean Firestore  : ${offlineQueueRef.current.length} Tiket`, 'guru');
              addLog(`   Murid Membandel    : ${bolosCountReal} Anak (DO tdk dihitung)`, 'guru');
              addLog(`   Interval Rutin     : ${dynamicInterval / 60000} Menit`, 'guru');
              addLog(`   -------------------------------------------------`, 'guru');
              addLog(`   📋 PREDIKSI JADWAL PANGGILAN KELAS:`, 'guru');
              
              sArray.forEach((s, idx) => {
                 if (s.tl === 999999) {
                    addLog(`      ${idx+1}. ${s.id.padEnd(12)} | ${s.status.padEnd(12)} | [${s.badge.padEnd(11)}] -> Dicoret dari Jadwal`, 'guru');
                 } else if (s.tl === 0) {
                    addLog(`      ${idx+1}. ${s.id.padEnd(12)} | ${s.status.padEnd(12)} | [${s.badge.padEnd(11)}] -> SEGERA DIPANGGIL`, 'guru');
                 } else {
                    addLog(`      ${idx+1}. ${s.id.padEnd(12)} | ${s.status.padEnd(12)} | [${s.badge.padEnd(11)}] -> ± ${s.tl} detik lagi`, 'guru');
                 }
              });
              addLog(`-------------------------------------------`, 'guru');
           }
      }
    }, 5000);
    window._simInterval = interval;
    
    return () => clearInterval(interval);
  }, []);

  // 3. Firebase Background Queue Processor (Mimics processFirebaseQueue)
  useEffect(() => {
    if (window._fbInterval) clearInterval(window._fbInterval);
    const fbInterval = setInterval(() => {
      // Hanya proses jika WiFi hidup dan masih ada antrean
      if (envRef.current.internetDrop) return;
      if (offlineQueueRef.current.length > 0) {
        const item = offlineQueueRef.current[0];
        offlineQueueRef.current.shift(); // FIFO (First In First Out)
        
        addLog(`-> Memulai Firebase Upload untuk: ${item.docId}...`, 'guru');
        
        setFirebaseQueue(prev => [...prev, { id: item.docId, ...item.firestoreData }]);
        
        setDoc(doc(db, "Activity", item.docId), item.firestoreData)
          .then(() => {
             addLog(`Firestore Upload Sukses (200)`, 'guru');
          })
          .catch((e) => {
             addLog(`❌ Gagal Upload Data! ${e.message}`, 'error');
          });
      }
    }, 2000);
    window._fbInterval = fbInterval;
    return () => clearInterval(fbInterval);
  }, []);

  // 4. Firebase Uploader Enqueue
  const enqueueFirebase = (data) => {
    const epoch = Math.floor(Date.now() / 1000);
    const isoStr = new Date().toISOString();
    const docId = `${data.deviceId}_${epoch}_${data.seqNum}`;
    
    const formattedStatus = data.trapStatus.charAt(0).toUpperCase() + data.trapStatus.slice(1).toLowerCase();

    const firestoreData = {
      batteryPercentage: Math.floor(data.batteryPercentage),
      deviceId: data.deviceId,
      lastUpdate: epoch,
      limitSwitch: data.limitSwitch,
      message: `Antrean 1 | Sensor Jarak: ${data.rangeSensor < 50 ? 'TERHALANG TIKUS' : 'OKE'}`,
      rangeSensor: data.rangeSensor,
      seqNum: data.seqNum,
      signalStrength: Math.floor(data.baseSignal + (Math.random() * 8 - 4)), // Realistic signal fluctuation
      tikusTertangkap: data.tikusTertangkap,
      tikusTime: 0,
      trapStatus: formattedStatus,
      uploadTime: isoStr,
      uploadTimeEpoch: epoch
    };

    offlineQueueRef.current.push({ docId, firestoreData });
    addLog(`>>> Data dimasukkan ke antrean Firebase. (Sisa: ${offlineQueueRef.current.length})`, 'guru');
  };

  return (
    <SimulationContext.Provider value={{ traps, addTrapArray, triggerLimitSwitch, resetTrap, logs, addLog, firebaseQueue, togglePower }}>
      {children}
    </SimulationContext.Provider>
  );
};
