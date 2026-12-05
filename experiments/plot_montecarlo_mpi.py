#!/usr/bin/env python3
"""
plot_montecarlo_mpi.py - Consolida el barrido MPI del Monte Carlo y genera
las tablas y las graficas del Reto 3.

Lee:
  experiments/resultados/mc_mpi_raw.csv        barrido de desempeno
  experiments/resultados/mc_mpi_validacion.csv  validacion de los estimadores

Genera:
  mc_mpi_speedup.csv      speedup y eficiencia de cada P
  mc_mpi_eficiencia.csv   desglose del tiempo por etapa y costo por muestra
  mc_mpi_precision.csv    dispersion del estimador por estrategia
  mc_mpi_speedup.png      speedup frente a la cantidad de procesos
  mc_mpi_comunicacion.png reparto del tiempo entre calculo y comunicacion
  mc_mpi_precision.png    dispersion del estimador frente a la teorica
"""
import csv
import os
import statistics

import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt

BASE = os.environ.get('MC_BASE', 'experiments/resultados')
PREFIJO = os.environ.get('MC_PREFIJO', 'mc_mpi')
RAW = f'{BASE}/{PREFIJO}_raw.csv'
RAW_LOCAL = os.environ.get('MC_RAW_LOCAL', 'experiments/resultados/local/mc_mpi_raw.csv')
VALID = f'{BASE}/{PREFIJO}_validacion.csv'

COLOR_EST = {'reparto': 'C0', 'replicar': 'C1', 'misma_semilla': 'C2'}
COLOR_ALG = {'dartboard': 'C0', 'buffon': 'C1'}


def leer_raw():
    """Minimo por configuracion, como en el barrido del Reto 2."""
    datos = {}
    if not os.path.exists(RAW):
        return datos
    with open(RAW) as f:
        for row in csv.DictReader(f):
            clave = (row['algoritmo'], row['estrategia'], int(row['N']), int(row['P']))
            d = datos.setdefault(clave, {
                'tiempo': float('inf'), 'tiempo_compute': float('inf'),
                'tiempo_reduce': float('inf'), 'tiempo_iniciar': float('inf'),
                'pi_est': float(row['pi_est']), 'aciertos': int(row['aciertos']),
                'z_score': float(row['z_score']),
                'pi_rank_desv': float(row['pi_rank_desv']),
                'n': 0,
            })
            d['tiempo'] = min(d['tiempo'], float(row['tiempo']))
            d['tiempo_compute'] = min(d['tiempo_compute'], float(row['tiempo_compute']))
            d['tiempo_reduce'] = min(d['tiempo_reduce'], float(row['tiempo_reduce']))
            d['tiempo_iniciar'] = min(d['tiempo_iniciar'], float(row['tiempo_iniciar']))
            d['n'] += 1
            d['marca_tiempo'] = int(row.get('marca_tiempo', 0) or 0)
    return datos


datos = leer_raw()
if not datos:
    raise SystemExit(f"ERROR: no hay datos en {RAW}. Ejecuta experiments/medir_montecarlo_mpi.sh primero.")

# N de referencia para las figuras: el mayor disponible en la estrategia
# reparto, que es la que tiene el barrido completo.
ns_reparto = sorted({n for _, e, n, _ in datos if e == 'reparto'})
algoritmos = sorted({a for a, _, _, _ in datos})
estrategias = sorted({e for _, e, _, _ in datos})
ns = sorted({n for _, _, n, _ in datos})
procesos = sorted({p for _, _, _, p in datos})
print(f"  Algoritmos : {algoritmos}")
print(f"  Estrategias: {estrategias}")
print(f"  N          : {ns}")
print(f"  N (reparto): {ns_reparto}")
print(f"  P          : {procesos}")


# --- Tabla de speedup y eficiencia ---
# La referencia es el P = 1 del MISMO algoritmo en la MISMA maquina: es la
# unica comparacion que no mezcla hardware.
filas_s = [['algoritmo', 'estrategia', 'N', 'P', 'tiempo_ref(s)', 'tiempo(s)',
            'speedup', 'eficiencia', 'speedup_ideal']]
filas_e = [['algoritmo', 'estrategia', 'N', 'P', 'tiempo_total(s)', 'tiempo_compute(s)',
            'tiempo_reduce(s)', 'frac_computo', 'frac_comunicacion', 'ns_por_muestra',
            'ns_por_muestra_ref', 'eficiencia_pct']]

for alg in algoritmos:
    for est in estrategias:
        for n in ns:
            ref = datos.get((alg, est, n, 1))
            if ref is None:
                continue
            for p in procesos:
                d = datos.get((alg, est, n, p))
                if d is None:
                    continue
                t_ref = ref['tiempo']
                t = d['tiempo']
                speedup = t_ref / t if t > 0 else 0.0
                filas_s.append([alg, est, n, p, f'{t_ref:.9f}', f'{t:.9f}',
                                f'{speedup:.3f}', f'{100 * speedup / p:.1f}', p])
                ns_muestra = t * 1e9 / n
                ns_ref = t_ref * 1e9 / n
                filas_e.append([
                    alg, est, n, p, f'{t:.9f}', f'{d["tiempo_compute"]:.9f}',
                    f'{d["tiempo_reduce"]:.9f}',
                    f'{100 * d["tiempo_compute"] / t:.2f}',
                    f'{100 * d["tiempo_reduce"] / t:.2f}',
                    f'{ns_muestra:.3f}', f'{ns_ref:.3f}',
                    f'{100 * speedup / p:.1f}',
                ])

with open(f'{BASE}/{PREFIJO}_speedup.csv', 'w', newline='') as f:
    csv.writer(f).writerows(filas_s)
print(f"  -> {BASE}/mc_mpi_speedup.csv")

with open(f'{BASE}/{PREFIJO}_eficiencia.csv', 'w', newline='') as f:
    csv.writer(f).writerows(filas_e)
print(f"  -> {BASE}/mc_mpi_eficiencia.csv")


# --- Tabla de precision ---
filas_p = [['algoritmo', 'estrategia', 'P', 'sigma_nominal', 'desv_observada',
            'ratio_desv', 'ratio_ranks', 'z_media', 'z_rank_max', 'valido']]
if os.path.exists(VALID):
    with open(VALID) as f:
        for row in csv.DictReader(f):
            filas_p.append([row['algoritmo'], row['estrategia'], row['P'],
                            row['sigma_nominal'], row['desv'], row['ratio_desv'],
                            row['ratio_ranks'], row['z_media'], row['z_rank_max'],
                            row['valido']])
    with open(f'{BASE}/{PREFIJO}_precision.csv', 'w', newline='') as f:
        csv.writer(f).writerows(filas_p)
    print(f"  -> {BASE}/mc_mpi_precision.csv")


# --- Figura 1: speedup ---
# Una curva por tamano de matriz para la estrategia reparto (la que reparte
# el trabajo) y, para el tamano mayor, la curva de la estrategia replicar
# (que no reparte: cada proceso hace el trabajo completo, asi que su speedup
# se queda en 1 y su ganancia esta en la precision, no en el tiempo).
fig, axes = plt.subplots(1, len(algoritmos), figsize=(6.5 * len(algoritmos), 5.2),
                         squeeze=False)
for j, alg in enumerate(algoritmos):
    ax = axes[0][j]
    for i, n in enumerate(ns_reparto):
        xs, ys = [], []
        base = datos.get((alg, 'reparto', n, 1))
        if base is None:
            continue
        for p in procesos:
            d = datos.get((alg, 'reparto', n, p))
            if d is None:
                continue
            xs.append(p)
            ys.append(base['tiempo'] / d['tiempo'])
        if xs:
            ax.plot(xs, ys, 'o-', label=f'reparto, N={n}', linewidth=2,
                    color=f'C{i}', markersize=7)

    n_max = ns_reparto[-1] if ns_reparto else ns[-1]
    base = datos.get((alg, 'replicar', n_max, 1))
    if base is not None:
        xs, ys = [], []
        for p in procesos:
            d = datos.get((alg, 'replicar', n_max, p))
            if d is None:
                continue
            xs.append(p)
            ys.append(base['tiempo'] / d['tiempo'])
        if xs:
            ax.plot(xs, ys, 's--', label=f'replicar, N={n_max}', linewidth=2,
                    color='C3', markersize=7)

    ax.plot(procesos, procesos, '--', color='gray', linewidth=1.2,
            label='escalamiento ideal')
    ax.set_xlabel('Cantidad de procesos (P)')
    ax.set_ylabel('Speedup (vs P=1 en la misma maquina)')
    ax.set_title(f'{alg}')
    ax.set_xticks(procesos)
    ax.grid(True, alpha=0.3)
    ax.legend(fontsize=9)
fig.suptitle('Monte Carlo con MPI: speedup frente a la cantidad de procesos',
             fontsize=13, y=1.02)
plt.tight_layout()
plt.savefig(f'{BASE}/{PREFIJO}_speedup.png', dpi=120, bbox_inches='tight')
plt.close()
print(f"  -> {BASE}/mc_mpi_speedup.png")


# --- Figura 2: reparto del tiempo entre calculo y comunicacion ---
n_fig = ns_reparto[-1] if ns_reparto else ns[-1]
fig, axes = plt.subplots(1, 2, figsize=(13, 5.2))

# Izquierda: fraccion del tiempo que se va en la reduccion, por P.
ax = axes[0]
for i, alg in enumerate(algoritmos):
    xs, ys = [], []
    for p in procesos:
        d = datos.get((alg, 'reparto', n_fig, p))
        if d is None or d['tiempo'] <= 0:
            continue
        xs.append(p)
        ys.append(100 * d['tiempo_reduce'] / d['tiempo'])
    if xs:
        ax.plot(xs, ys, 'o-', label=alg, linewidth=2,
                color=COLOR_ALG.get(alg), markersize=7)
ax.set_yscale('log')
ax.set_xlabel('Cantidad de procesos (P)')
ax.set_ylabel('% del tiempo en la reduccion')
ax.set_title(f'Costo de la comunicacion (N={n_fig})')
ax.set_xticks(procesos)
ax.grid(True, alpha=0.3, which='both')
ax.legend(fontsize=9)

# Derecha: costo por muestra en funcion de P.
ax = axes[1]
for i, alg in enumerate(algoritmos):
    xs, ys = [], []
    for p in procesos:
        d = datos.get((alg, 'reparto', n_fig, p))
        if d is None:
            continue
        xs.append(p)
        ys.append(d['tiempo'] * 1e9 / n_fig)
    if xs:
        ax.plot(xs, ys, 'o-', label=alg, linewidth=2,
                color=COLOR_ALG.get(alg), markersize=7)
ax.set_xlabel('Cantidad de procesos (P)')
ax.set_ylabel('ns por muestra')
ax.set_title(f'Costo por muestra (N={n_fig})')
ax.set_xticks(procesos)
ax.grid(True, alpha=0.3)
ax.legend(fontsize=9)

plt.suptitle('Donde se va el tiempo: el costo de la comunicacion es marginal',
             fontsize=13, y=1.02)
plt.tight_layout()
plt.savefig(f'{BASE}/{PREFIJO}_comunicacion.png', dpi=120, bbox_inches='tight')
plt.close()
print(f"  -> {BASE}/mc_mpi_comunicacion.png")


# --- Figura 3: dispersion del estimador por estrategia ---
fig, ax = plt.subplots(figsize=(10, 5.5))
etiquetas, valores, colores = [], [], []
if os.path.exists(VALID):
    with open(VALID) as f:
        for row in csv.DictReader(f):
            etiquetas.append(f"{row['algoritmo']}\n{row['estrategia']}\nP={row['P']}")
            valores.append(float(row['ratio_desv']))
            colores.append(COLOR_EST.get(row['estrategia'], 'C3'))
ax.bar(range(len(valores)), valores, color=colores, edgecolor='black', linewidth=0.5)
ax.axhspan(0.75, 1.35, color='green', alpha=0.12)
ax.axhline(1.0, color='green', linestyle='--', linewidth=1.2)
ax.set_xticks(range(len(etiquetas)))
ax.set_xticklabels(etiquetas, fontsize=8)
ax.set_ylabel('Dispersion observada / dispersion nominal')
ax.set_title('Independencia de los flujos: dispersion del estimador frente a la teorica\n'
             '(banda verde = rango aceptable; por encima = los flujos estan correlacionados)')
ax.grid(True, axis='y', alpha=0.3)
plt.tight_layout()
plt.savefig(f'{BASE}/{PREFIJO}_precision.png', dpi=120, bbox_inches='tight')
plt.close()
print(f"  -> {BASE}/mc_mpi_precision.png")


# --- Resumen en consola ---
print()
print("  Speedup de la estrategia reparto (referencia: P=1 de la misma maquina):")
for alg in algoritmos:
    print(f"    {alg}:")
    for n in ns:
        base = datos.get((alg, 'reparto', n, 1))
        if base is None:
            continue
        linea = f"      N={n:<11}"
        for p in procesos:
            d = datos.get((alg, 'reparto', n, p))
            linea += f"{base['tiempo'] / d['tiempo']:>7.2f}x " if d else "     n/a "
        print(linea)
    print(f"      {'':11}" + "".join(f"{'P=' + str(p):>8}" for p in procesos))
print()
print("  Fraccion del tiempo dedicada a la reduccion (N=%d):" % n_fig)
for alg in algoritmos:
    for p in procesos:
        d = datos.get((alg, 'reparto', n_fig, p))
        if d and d['tiempo'] > 0:
                    print(f"    {alg:<10} P={p:<3} {100 * d['tiempo_reduce'] / d['tiempo']:>8.4f}%")
print()
print("Listo.")
