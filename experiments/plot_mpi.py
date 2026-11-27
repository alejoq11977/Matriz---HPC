"""
plot_mpi.py - Consolida los resultados del barrido MPI y genera las tablas y
graficas del Caso de Estudio 3.

Lee:
  experiments/resultados/mpi_raw.csv        barrido de desempeno
  experiments/resultados/mpi_validacion.csv  test de correctitud

Genera:
  mpi_speedup.csv        speedup de cada P frente al secuencial
  mpi_tiempos_etapas.csv desglose por etapa (scatter/bcast/compute/gather)
  mpi_speedup.png        speedup frente al numero de procesos
  mpi_etapas.png         participacion de cada etapa en el tiempo total
"""
import csv
import os
import statistics
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt

BASE = 'experiments/resultados'
RAW = f'{BASE}/mpi_raw.csv'
VALID = f'{BASE}/mpi_validacion.csv'

COLOR = {'secuencial': 'C3', 'scatter': 'C0', 'bcast': 'C1',
         'compute': 'C2', 'gather': 'C4'}


def leer_raw():
    datos = {}
    if not os.path.exists(RAW):
        return datos
    with open(RAW) as f:
        for row in csv.DictReader(f):
            try:
                clave = (int(row['P']), int(row['N']))
                datos.setdefault(clave, []).append({
                    't_total': float(row['t_total']),
                    't_scatter': float(row['t_scatter']),
                    't_bcast': float(row['t_bcast']),
                    't_compute': float(row['t_compute']),
                    't_gather': float(row['t_gather']),
                    't_comm': float(row['t_comm']),
                    'bytes': int(row['bytes']),
                    'pi_est': float(row['pi_est']) if row.get('pi_est') else '',
                })
            except (ValueError, KeyError):
                continue
    return datos


datos = leer_raw()
if not datos:
    raise SystemExit(f"ERROR: no hay datos en {RAW}. Ejecuta experiments/medir_mpi.sh primero.")

procesos = sorted({p for p, _ in datos})
ns = sorted({n for _, n in datos})
print(f"  Procesos: {procesos}")
print(f"  N: {ns}")


def minimo_por(p, n, campo='t_total'):
    vals = [d[campo] for d in datos.get((p, n), [])]
    return min(vals) if vals else None


def mediana_por(p, n, campo='t_total'):
    vals = [d[campo] for d in datos.get((p, n), [])]
    return statistics.median(vals) if vals else None


# --- Secuencial de referencia: el tiempo del caso P=1 con el programa MPI ---
# Es la misma maquina y el mismo kernel, asi que es la referencia justa.
seq = {}
for n in ns:
    t = minimo_por(1, n)
    if t is not None:
        seq[n] = t

# --- Tabla de speedup ---
header_s = ['N', 'P', 'T_secuencial(s)', 'T_mpi(s)', 'speedup',
            'bytes_comunicados', 'bytes_por_segundo']
filas_s = [header_s]
for n in ns:
    for p in procesos:
        t = minimo_por(p, n)
        if t is None or n not in seq:
            continue
        b = minimo_por(p, n, 'bytes')
        bw = (b / t) if (b and t > 0) else 0
        filas_s.append([n, p, f'{seq[n]:.6f}', f'{t:.6f}',
                        f'{seq[n] / t:.3f}', b, f'{bw:.3e}'])

with open(f'{BASE}/mpi_speedup.csv', 'w', newline='') as f:
    csv.writer(f).writerows(filas_s)
print(f"  -> {BASE}/mpi_speedup.csv")

# --- Tabla de desglose por etapas ---
header_e = ['N', 'P', 't_scatter(s)', 't_bcast(s)', 't_compute(s)',
            't_gather(s)', 't_comm(s)', 't_total(s)', '%_computo', '%_comunicacion']
filas_e = [header_e]
for n in ns:
    for p in procesos:
        t = minimo_por(p, n)
        if t is None:
            continue
        ts = minimo_por(p, n, 't_scatter')
        tb = minimo_por(p, n, 't_bcast')
        tc = minimo_por(p, n, 't_compute')
        tg = minimo_por(p, n, 't_gather')
        filas_e.append([
            n, p, f'{ts:.6f}', f'{tb:.6f}', f'{tc:.6f}', f'{tg:.6f}',
            f'{ts + tb + tg:.6f}', f'{t:.6f}',
            f'{100 * tc / t:.1f}', f'{100 * (ts + tb + tg) / t:.1f}',
        ])

with open(f'{BASE}/mpi_tiempos_etapas.csv', 'w', newline='') as f:
    csv.writer(f).writerows(filas_e)
print(f"  -> {BASE}/mpi_tiempos_etapas.csv")

# --- Grafica 1: speedup ---
fig, ax = plt.subplots(figsize=(10, 5.5))
for i, n in enumerate(ns):
    xs, ys = [], []
    for p in procesos:
        t = minimo_por(p, n)
        if t is None or n not in seq:
            continue
        xs.append(p)
        ys.append(seq[n] / t)
    if xs:
        ax.plot(xs, ys, 'o-', label=f'N={n}', linewidth=2,
                color=f'C{i}', markersize=8)

ax.axhline(1.0, color='black', linestyle='--', linewidth=1.2,
           label='empate con el secuencial')
ax.set_xlabel('Cantidad de procesos (P)')
ax.set_ylabel('Speedup (vs P=1 en la misma maquina)')
ax.set_title('MPI: speedup del speedup frente a la version secuencial')
ax.set_xticks(procesos)
ax.grid(True, alpha=0.3)
ax.legend(fontsize=9)
plt.tight_layout()
plt.savefig(f'{BASE}/mpi_speedup.png', dpi=120)
plt.close()
print(f"  -> {BASE}/mpi_speedup.png")

# --- Grafica 2: participacion de cada etapa ---
fig, axes = plt.subplots(1, 2, figsize=(13, 5.5))

# Panel izquierdo: barras apiladas de las etapas (para el N mayor)
n_ref = max(ns)
ax = axes[0]
etiquetas_etapa = ['scatter', 'bcast', 'compute', 'gather']
colores_etapa = [COLOR[e] for e in etiquetas_etapa]
bottom = [0.0] * len(procesos)
for etapa, color in zip(etiquetas_etapa, colores_etapa):
    vals = []
    for p in procesos:
        v = minimo_por(p, n_ref, f't_{etapa}')
        vals.append(v if v is not None else 0.0)
    ax.bar(range(len(procesos)), vals, 0.6, bottom=bottom, label=etapa,
           color=color, edgecolor='black', linewidth=0.5)
    bottom = [b + v for b, v in zip(bottom, vals)]

ax.set_xticks(range(len(procesos)))
ax.set_xticklabels([f'P={p}' for p in procesos])
ax.set_ylabel('Tiempo (s)')
ax.set_title(f'Desglose por etapa (N={n_ref})')
ax.legend(fontsize=9)
ax.grid(True, axis='y', alpha=0.3)

# Panel derecho: porcentaje de comunicacion
ax = axes[1]
for i, n in enumerate(ns):
    xs, ys = [], []
    for p in procesos:
        t = minimo_por(p, n)
        tc = minimo_por(p, n, 't_compute')
        if t is None or tc is None or t == 0:
            continue
        xs.append(p)
        ys.append(100 * (t - tc) / t)
    if xs:
        ax.plot(xs, ys, 'o-', label=f'N={n}', linewidth=2, color=f'C{i}',
                markersize=8)

ax.set_xlabel('Cantidad de procesos (P)')
ax.set_ylabel('% del tiempo dedicado a comunicar')
ax.set_title('Cuanto del tiempo se va en comunicacion')
ax.set_xticks(procesos)
ax.grid(True, alpha=0.3)
ax.legend(fontsize=9)

plt.suptitle('MPI: donde se va el tiempo en memoria distribuida',
             fontsize=13, y=1.02)
plt.tight_layout()
plt.savefig(f'{BASE}/mpi_etapas.png', dpi=120, bbox_inches='tight')
plt.close()
print(f"  -> {BASE}/mpi_etapas.png")

# --- Resumen en consola ---
print()
print("  Speedup (P=1 es la referencia secuencial en la misma maquina):")
print(f"    {'N':>6} " + " ".join(f"{'P=' + str(p):>9}" for p in procesos))
for n in ns:
    fila = f"    {n:>6} "
    for p in procesos:
        t = minimo_por(p, n)
        fila += f"{(seq[n] / t):>8.2f}x " if t and n in seq else "      n/a "
    print(fila)

print()
print("  Validacion de correctitud:")
if os.path.exists(VALID):
    with open(VALID) as f:
        for row in csv.DictReader(f):
            print(f"    P={row['P']} N={row['N_EVAL']}: {row['validado']}")

print("Listo.")
