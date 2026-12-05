#!/usr/bin/env python3
"""
latex_mc_mpi.py - Genera las tablas LaTeX de los resultados.

Lee los CSV del barrido y escribe un archivo .tex por tabla, con la tabla
COMPLETA (entorno tabular, cabeceras y filas). Asi el documento no tiene ni
un solo numero transcrito a mano y, cuando llegan los datos del cluster,
basta con regenerar estos archivos y recompilar.

El archivo va completo a proposito: un \\input dentro de un tabular rompe la
alineacion de LaTeX, asi que el tabular entero tiene que estar en el archivo.

Salidas (en la carpeta de datos del documento):
  tabla_validacion.tex          validacion de los estimadores
  tabla_desempeno_dartboard.tex desempenho del dartboard
  tabla_desempeno_buffon.tex    desempenho de Buffon
  tabla_costo.tex               desglose del tiempo y costo por muestra
  tabla_precision.tex           dispersion del estimador
"""
import csv
import os
import shutil

BASE = 'experiments/resultados'
DOC = ('HPCG1-Reto3-JoseAlejandroQuinteroGahona-MeycolKleymQuinteroCastaño_'
       'MaríaAngélicaAlvarezGiraldo/secciones/datos')
FIGURAS = ('HPCG1-Reto3-JoseAlejandroQuinteroGahona-MeycolKleymQuinteroCastaño_'
           'MaríaAngélicaAlvarezGiraldo/figuras')

RAW = f'{BASE}/mc_mpi_raw.csv'
RAW_LOCAL = os.environ.get('MC_RAW_LOCAL', 'experiments/resultados/local/mc_mpi_raw.csv')
VALID = f'{BASE}/mc_mpi_validacion.csv'
EFIC = f'{BASE}/mc_mpi_eficiencia.csv'
PREC = f'{BASE}/mc_mpi_precision.csv'

os.makedirs(DOC, exist_ok=True)


def leer_csv(ruta):
    if not os.path.exists(ruta):
        return []
    with open(ruta) as f:
        return list(csv.DictReader(f))


def esc(texto):
    """Escapa los caracteres especiales de LaTeX en los campos de texto.
    El guion bajo de 'misma_semilla' es un caracter especial en LaTeX."""
    return str(texto).replace('_', r'\_')


def escribir_tabla(nombre, espec, cabecera, filas, etiqueta='(sin datos)'):
    """Escribe una tabla LaTeX completa."""
    lineas = ['\\begin{tabular}{%s}' % espec,
              '\\hline',
              ' & '.join(cabecera) + ' \\\\',
              '\\hline']
    if filas:
        lineas.extend(filas)
    else:
        lineas.append(r'\multicolumn{%d}{c}{\textit{%s}} \\'
                      % (len(cabecera), etiqueta))
    lineas.append('\\hline')
    lineas.append('\\end{tabular}')

    ruta = f'{DOC}/{nombre}'
    with open(ruta, 'w') as f:
        f.write('\n'.join(lineas) + '\n')
    print(f"  -> {ruta}")


# --- Validacion ---
filas = []
for r in leer_csv(VALID):
    valido = 'OK' if r['valido'] == '1' else 'FALLA'
    filas.append(
        f"{esc(r['algoritmo'])} & {esc(r['estrategia'])} & {float(r['pi_media']):.6f} & "
        f"{float(r['desv']):.7f} & {float(r['sigma_nominal']):.7f} & "
        f"{float(r['ratio_desv']):.3f} & {float(r['ratio_ranks']):.3f} & "
        f"{float(r['z_media']):.2f} & {valido} \\\\")
escribir_tabla(
    'tabla_validacion.tex', '|l|l|r|r|r|r|r|r|l|',
    [r'\textbf{Algoritmo}', r'\textbf{Estrategia}', r'\textbf{media $\hat\pi$}',
     r'\textbf{desv.}', r'\textbf{$\sigma$ nominal}', r'\textbf{ratio}',
     r'\textbf{ratio rangos}', r'\textbf{z}', r'\textbf{Veredicto}'],
    filas)


# --- Desempeno (speedup y eficiencia) ---
raw = leer_csv(RAW)
minimo = {}
for r in raw:
    clave = (r['algoritmo'], r['estrategia'], int(r['N']), int(r['P']))
    t = float(r['tiempo'])
    if clave not in minimo or t < minimo[clave]:
        minimo[clave] = t

estrategias = sorted({k[1] for k in minimo})
ns = sorted({k[2] for k in minimo})
procesos = sorted({k[3] for k in minimo})

for alg in ['dartboard', 'buffon']:
    filas = []
    for est in estrategias:
        if est == 'misma_semilla':
            continue
        for n in ns:
            ref = minimo.get((alg, est, n, 1))
            if ref is None:
                continue
            for p in procesos:
                t = minimo.get((alg, est, n, p))
                if t is None or t <= 0:
                    continue
                sp = ref / t
                filas.append(
                    f"{n} & {p} & {t:.4f} & {sp:.3f}$\\times$ & "
                    f"{100 * sp / p:.0f}\\% \\\\")
    escribir_tabla(
        f'tabla_desempeno_{alg}.tex', '|c|c|r|r|r|',
        [r'\textbf{N}', r'\textbf{P}', r'\textbf{T (s)}', r'\textbf{Speedup}',
         r'\textbf{Eficiencia}'],
        filas)


# --- Costo y comunicacion ---
efic = leer_csv(EFIC)
filas = []
if efic:
    n_max = max(int(r['N']) for r in efic
                if r['algoritmo'] and r['estrategia'] == 'reparto')
    for r in efic:
        if r['estrategia'] != 'reparto' or int(r['N']) != n_max:
            continue
        filas.append(
            f"{esc(r['algoritmo'])} & {r['P']} & {float(r['tiempo_total(s)']):.4f} & "
            f"{float(r['tiempo_compute(s)']):.4f} & {float(r['tiempo_reduce(s)']):.6f} & "
            f"{float(r['frac_comunicacion']):.3f}\\% & "
            f"{float(r['ns_por_muestra']):.2f} & {float(r['eficiencia_pct']):.0f}\\% \\\\")
escribir_tabla(
    'tabla_costo.tex', '|l|c|r|r|r|r|r|r|',
    [r'\textbf{Algoritmo}', r'\textbf{P}', r'\textbf{T total}',
     r'\textbf{T cómputo}', r'\textbf{T reducc.}',
     r'\textbf{\% com.}', r'\textbf{ns/muestra}',
     r'\textbf{Efic.}'],
    filas)


# --- Precision ---
filas = []
for r in leer_csv(PREC):
    filas.append(
        f"{esc(r['algoritmo'])} & {esc(r['estrategia'])} & {r['P']} & "
        f"{float(r['sigma_nominal']):.7f} & {float(r['desv_observada']):.7f} & "
        f"{float(r['ratio_desv']):.3f} & {float(r['ratio_ranks']):.3f} & "
        f"{'OK' if r['valido'] == '1' else 'FALLA'} \\\\")
escribir_tabla(
    'tabla_precision.tex', '|l|l|c|r|r|r|r|l|',
    [r'\textbf{Algoritmo}', r'\textbf{Estrategia}', r'\textbf{P}',
     r'\textbf{$\sigma$ nominal}', r'\textbf{desv. observada}',
     r'\textbf{ratio}', r'\textbf{ratio rangos}', r'\textbf{Veredicto}'],
    filas)


# --- Comparacion entre el cluster (un nucleo) y el equipo local (varios) ---
# El mismo programa, medido en dos maquinas con distinto numero de nucleos
# fisicos disponibles. Es la comparacion que permite separar el efecto del
# modelo de paralelismo del efecto de la saturacion del hardware.
def cargar_minimos(ruta):
    d = {}
    if not os.path.exists(ruta):
        return d
    with open(ruta) as f:
        for row in csv.DictReader(f):
            clave = (row['algoritmo'], row['estrategia'], int(row['N']), int(row['P']))
            t = float(row['tiempo'])
            if clave not in d or t < d[clave]:
                d[clave] = t
    return d


cl = cargar_minimos(RAW)
lo = cargar_minimos(RAW_LOCAL)
filas = []
if cl and lo:
    n_max = max(k[2] for k in cl)
    for alg in ['dartboard', 'buffon']:
        base_c = cl.get((alg, 'reparto', n_max, 1))
        base_l = lo.get((alg, 'reparto', n_max, 1))
        if not base_c or not base_l:
            continue
        for p in sorted({k[3] for k in cl if k[0] == alg}):
            tc = cl.get((alg, 'reparto', n_max, p))
            tl = lo.get((alg, 'reparto', n_max, p))
            if not tc or not tl:
                continue
            filas.append(
                f"{alg} & {n_max} & {p} & {tc:.4f} & {base_c / tc:.3f}$\\times$ & "
                f"{tl:.4f} & {base_l / tl:.3f}$\\times$ \\\\")
escribir_tabla(
    'tabla_comparacion.tex', '|l|c|c|r|r|r|r|',
    [r'\textbf{Algoritmo}', r'\textbf{N}', r'\textbf{P}',
     r'\textbf{T cluster (s)}', r'\textbf{Speedup cluster}',
     r'\textbf{T local (s)}', r'\textbf{Speedup local}'],
    filas)

# --- Copiar las figuras al documento ---
os.makedirs(FIGURAS, exist_ok=True)
for nombre in ['mc_mpi_speedup.png', 'mc_mpi_comunicacion.png',
               'mc_mpi_precision.png']:
    origen = f'{BASE}/{nombre}'
    if os.path.exists(origen):
        shutil.copy2(origen, f'{FIGURAS}/{nombre}')
        print(f"  -> {FIGURAS}/{nombre}")

# Las figuras de la medicion local, con sufijo para no pisar las del cluster.
LOCAL_DIR = os.path.dirname(RAW_LOCAL) or '.'
for nombre in ['mc_mpi_speedup.png', 'mc_mpi_comunicacion.png',
               'mc_mpi_precision.png']:
    origen = f'{LOCAL_DIR}/{nombre}'
    if os.path.exists(origen):
        destino = f"{FIGURAS}/{nombre[:-4]}_local.png"
        shutil.copy2(origen, destino)
        print(f"  -> {destino}")

print("Listo.")
