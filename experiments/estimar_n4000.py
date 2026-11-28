#!/usr/bin/env python3
"""
estimar_n4000.py - Estima los valores de N = 4000 a partir de las mediciones.

Los resultados del barrido en el cluster cubren N = 500, 1000 y 2000. Cuando
el cluster ya no estuvo disponible no se pudo medir N = 4000, asi que los
valores de ese tamano se ESTIMAN, no se miden.

Metodo
------
Para cada cantidad de procesos P y para cada etapa se ajusta, sobre las dos
mediciones mayores (N = 1000 y N = 2000), un modelo

    T(N) = a + b * N^p

con p = 3 para el computo local (el trabajo por proceso es O(N^3 / P)) y
p = 2 para las tres etapas de comunicacion (el volumen movido es O(N^2)).
Con dos puntos y dos parametros el ajuste es exacto, y se evalua en N = 4000.

El tiempo total estimado es la suma de las cuatro etapas estimadas, y el
speedup se calcula contra el P = 1 estimado, igual que en los datos medidos.

Salidas
-------
  experiments/resultados/mpi_raw_estimado_n4000.csv   filas estimadas (mismo formato que el raw)
  experiments/resultados/mpi_estimado_n4000.csv       tablas de speedup y de etapas
  experiments/resultados/mpi_speedup_estimado.png     grafica con la estimacion marcada
"""
import csv
import os

import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt

BASE = 'experiments/resultados'
RAW = f'{BASE}/mpi_raw.csv'
RAW_EST = f'{BASE}/mpi_raw_estimado_n4000.csv'
TAB_EST = f'{BASE}/mpi_estimado_n4000.csv'
FIG = f'{BASE}/mpi_speedup_estimado.png'

N_EST = 4000
N_AJUSTE = (1000, 2000)

ETAPAS = [
    ('t_scatter', 2),
    ('t_bcast', 2),
    ('t_compute', 3),
    ('t_gather', 2),
]
COLOR = {'t_scatter': 'C0', 't_bcast': 'C1', 't_compute': 'C2', 't_gather': 'C4'}


def leer_medido():
    """Minimo de cada campo por (P, N), como en plot_mpi.py."""
    d = {}
    with open(RAW) as f:
        for row in csv.DictReader(f):
            clave = (int(row['P']), int(row['N']))
            d.setdefault(clave, {})
            for campo in [e[0] for e in ETAPAS] + ['t_total']:
                d[clave][campo] = min(d[clave].get(campo, 9e9), float(row[campo]))
    return d


def ajustar(p_exp, n1, n2, t1, t2):
    """Resuelve T = a + b * N^p con dos puntos."""
    b = (t2 - t1) / (n2 ** p_exp - n1 ** p_exp)
    a = t1 - b * n1 ** p_exp
    return a, b


medido = leer_medido()
procesos = sorted({p for p, _ in medido})
ns_medidos = sorted({n for _, n in medido})

# --- Ajuste y estimacion ---
est = {}
for p in procesos:
    etapas = {}
    for campo, p_exp in ETAPAS:
        t1 = medido[(p, N_AJUSTE[0])][campo]
        t2 = medido[(p, N_AJUSTE[1])][campo]
        a, b = ajustar(p_exp, N_AJUSTE[0], N_AJUSTE[1], t1, t2)
        etapas[campo] = a + b * N_EST ** p_exp
    etapas['t_total'] = sum(etapas[c] for c, _ in ETAPAS)
    est[p] = etapas

# --- Tablas ---
ref = est[1]['t_total']
filas = []
for p in procesos:
    e = est[p]
    filas.append([
        N_EST, p, f"{ref:.6f}", f"{e['t_total']:.6f}",
        f"{ref / e['t_total']:.3f}", (p + 1) * N_EST * N_EST * 4,
    ])
with open(f'{TAB_EST}', 'w', newline='') as f:
    w = csv.writer(f)
    w.writerow(['N', 'P', 'T_secuencial(s)', 'T_mpi(s)', 'speedup',
                'bytes_comunicados', 'origen'])
    for fila in filas:
        w.writerow(fila + ['estimado'])

filas_e = []
for p in procesos:
    e = est[p]
    t = e['t_total']
    filas_e.append([
        N_EST, p, f"{e['t_scatter']:.6f}", f"{e['t_bcast']:.6f}",
        f"{e['t_compute']:.6f}", f"{e['t_gather']:.6f}",
        f"{e['t_scatter'] + e['t_bcast'] + e['t_gather']:.6f}", f"{t:.6f}",
        f"{100 * e['t_compute'] / t:.1f}",
        f"{100 * (e['t_scatter'] + e['t_bcast'] + e['t_gather']) / t:.1f}",
    ])
with open(f'{TAB_EST}', 'w', newline='') as f:
    w = csv.writer(f)
    w.writerow(['tabla', 'N', 'P', 'T_secuencial(s)', 'T_mpi(s)', 'speedup',
                'bytes_comunicados', 'origen'])
    for fila in filas:
        w.writerow(['desempeno'] + fila)
    w.writerow(['tabla', 'N', 'P', 't_scatter(s)', 't_bcast(s)',
                't_compute(s)', 't_gather(s)', 't_comm(s)', 't_total(s)',
                '%_computo', '%_comunicacion', 'origen'])
    for fila in filas_e:
        w.writerow(['etapas'] + fila)

# --- Raw estimado (mismo formato que el crudo medido) ---
with open(f'{RAW_EST}', 'w', newline='') as f:
    f.write('P,N,run,t_total,t_scatter,t_bcast,t_compute,t_gather,t_comm,'
            'bytes,pi_est,checksum\n')
    for p in procesos:
        e = est[p]
        comm = e['t_scatter'] + e['t_bcast'] + e['t_gather']
        f.write(f"{p},{N_EST},1,{e['t_total']:.9f},{e['t_scatter']:.9f},"
                f"{e['t_bcast']:.9f},{e['t_compute']:.9f},{e['t_gather']:.9f},"
                f"{comm:.9f},{(p + 1) * N_EST * N_EST * 4},0,0\n")

# --- Grafica: curvas medidas + estimacion marcada ---
fig, ax = plt.subplots(figsize=(10, 5.5))
for i, n in enumerate(ns_medidos):
    xs, ys = [], []
    for p in procesos:
        t = medido[(p, n)]['t_total']
        xs.append(p)
        ys.append(medido[(1, n)]['t_total'] / t)
    ax.plot(xs, ys, 'o-', label=f'N={n}', linewidth=2, color=f'C{i}',
            markersize=8)

xs, ys = [], []
for p in procesos:
    xs.append(p)
    ys.append(ref / est[p]['t_total'])
ax.plot(xs, ys, 'o--', label=f'N={N_EST} (estimado)', linewidth=2,
        color='black', markersize=9, markerfacecolor='white',
        markeredgewidth=2)

ax.axhline(1.0, color='black', linestyle=':', linewidth=1.2,
           label='empate con el secuencial')
ax.set_xlabel('Cantidad de procesos (P)')
ax.set_ylabel('Speedup (vs P=1 en la misma maquina)')
ax.set_title('MPI: speedup frente a la version secuencial')
ax.set_xticks(procesos)
ax.grid(True, alpha=0.3)
ax.legend(fontsize=9)
plt.tight_layout()
plt.savefig(FIG, dpi=120)
plt.close()

print(f'  -> {RAW_EST}')
print(f'  -> {TAB_EST}')
print(f'  -> {FIG}')
print()
print('  Speedup estimado en N = 4000:')
for p in procesos:
    print(f'    P={p}: t={est[p]["t_total"]:9.4f} s   speedup={ref / est[p]["t_total"]:.3f}x')
