# Snimka performansi igre

Snimka služi za traženje pada FPS-a tijekom obične igre. Dok igra traje, `AVoxelWorld` svaki frame upiše jedan uzorak u
memoriju (`FPerfRecorder`, `VoxelPerfRecorder.h`), a kad igra završi (zatvaranje prozora, Stop u editoru, izlaz iz igre),
cijela snimka se zapiše u `Saved/PerfSessions/<datum>_<vrijeme>_frames.csv` i `_events.csv`. Tijekom igre se na disk ne
piše ništa, pa snimka ne utječe na mjerenje. Uzorak je oko 150 bajtova, pa pola sata na 60 FPS zauzima oko 16 MB.

Uzorak framea sadrži trajanje framea, vrijeme game threada, render threada, RHI threada i GPU-a (vrijednosti koje engine
izlaže za prethodni dovršeni frame), broj draw callova i trokuta, položaj igrača u blokovima, smjer pogleda (yaw i pitch),
brzinu i stanje (leti, pada, pliva, kamera pod vodom, kopa). Iz svijeta bilježi trajanje dijelova `AVoxelWorld::Tick`
(vizuali chunkova, tickovi blokova, svjetlo, čestice, voda) i streaminga, broj chunkova izgrađenih u frameu, odsječaka
podzemlja, učitanih chunkova, chunkova u generaciji i onih koji čekaju vizual. Jednom u sekundi bilježi broj instanci svih
chunkova, stvorenja, dropova i zauzetu memoriju.

Događaji su lom i postavljanje bloka, izgradnja vizuala chunka (trajanje i broj instanci) i garbage collection s
trajanjem.

Snimanje je uključeno zadano (`voxel.perf.record 1`); headless testovi (`-nullrhi`) se ne snimaju. `voxel.perf.save`
zapiše dosadašnju snimku bez prekida igre.

Analiza: `python Scripts/analyze_perf_session.py` (zadnja snimka) ili s putanjom do `_frames.csv`. Ispiše FPS i
percentile trajanja framea, što ograničava spore frameove (game thread, render thread ili GPU), razdoblja ispod 40 FPS s
položajem, pogledom i stanjem svijeta, najgore trzaje s događajima oko njih te FPS po broju draw callova, visini, nagibu
pogleda, brzini i broju instanci.
