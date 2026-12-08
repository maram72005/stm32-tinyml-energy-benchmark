"""
Lit la sortie du benchmark STM32 et cree les graphes automatiquement.

Deux facons de lui donner les resultats :
  1. Directement depuis la carte, par le port serie :
       python graphes_benchmark.py --port COM3 --carte F446
     (le programme attend le tableau COMPARAISON, puis s'arrete)
  2. Depuis un fichier texte ou tu as colle la sortie du terminal :
       python graphes_benchmark.py --fichier sortie_f446.txt --carte F446

Les resultats sont ajoutes dans resultats.csv (une ligne par carte et par frequence).
A chaque lancement, les graphes sont refaits avec TOUTES les cartes du CSV :
lance-le pour la F446, puis pour la U5, puis pour la N6, et les courbes se superposent.

Option : --courant 5.1,9.8,17,31.5,34  (mA, une valeur par frequence, mesure au multimetre)
         -> ajoute les graphes de courant et d'energie.
Option : --graphes-seulement  -> refait les graphes depuis resultats.csv sans rien lire.

Installation : pip install matplotlib pyserial
Les images sont enregistrees dans le dossier "graphes/".
"""

import argparse
import csv
import os
import re
import sys
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

TENSION_V = 3.3
FICHIER_CSV = "resultats.csv"
COLONNES = ["carte", "freq_MHz", "cycles", "temps_us", "justes", "nb_images", "courant_mA"]

RE_FREQ = re.compile(r"---\s*(\d+)\s*MHz\s*---")
RE_RES = re.compile(r"(\d+)\s*/\s*(\d+)\s*justes,\s*(\d+)\s*cycles,\s*(\d+)\s*us")


# ---------------------------------------------------------------------------
# Lecture de la sortie de la carte
# ---------------------------------------------------------------------------
def analyser_lignes(lignes):
    """Transforme les lignes du terminal en liste de mesures, une par frequence."""
    mesures, freq = [], None
    for ligne in lignes:
        m = RE_FREQ.search(ligne)
        if m:
            freq = int(m.group(1))
            continue
        m = RE_RES.search(ligne)
        if m and freq is not None:
            mesures.append({"freq_MHz": freq, "justes": int(m.group(1)),
                            "nb_images": int(m.group(2)), "cycles": int(m.group(3)),
                            "temps_us": int(m.group(4))})
            freq = None
    # si la carte a fait plusieurs tours, on garde le dernier resultat de chaque frequence
    par_freq = {m["freq_MHz"]: m for m in mesures}
    return [par_freq[f] for f in sorted(par_freq)]


def lire_fichier(chemin):
    with open(chemin, encoding="utf-8", errors="replace") as f:
        return analyser_lignes(f.readlines())


def lire_port_serie(port, baud):
    try:
        import serial
    except ImportError:
        sys.exit("Installe pyserial : pip install pyserial")
    print(f"Lecture de {port} a {baud} bauds... (appuie sur RESET de la carte si rien n'arrive)")
    lignes, dans_tableau = [], False
    with serial.Serial(port, baud, timeout=60) as s:
        while True:
            brut = s.readline()
            if not brut:
                sys.exit("Rien recu pendant 60 s : verifie le port et le baud rate.")
            ligne = brut.decode("utf-8", errors="replace").rstrip()
            print(ligne)
            lignes.append(ligne)
            if "COMPARAISON" in ligne:
                dans_tableau = True
            elif dans_tableau and ligne.startswith("====="):
                break
    return analyser_lignes(lignes)


# ---------------------------------------------------------------------------
# CSV : on accumule les cartes
# ---------------------------------------------------------------------------
def charger_csv():
    if not os.path.exists(FICHIER_CSV):
        return []
    with open(FICHIER_CSV, newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def enregistrer_csv(lignes):
    with open(FICHIER_CSV, "w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=COLONNES)
        w.writeheader()
        w.writerows(lignes)


def regrouper(lignes):
    """CSV -> {carte: {freq_MHz: [...], cycles: [...], ...}} trie par frequence."""
    cartes = {}
    for l in lignes:
        c = cartes.setdefault(l["carte"], {k: [] for k in COLONNES[1:]})
        c["freq_MHz"].append(int(l["freq_MHz"]))
        c["cycles"].append(int(l["cycles"]))
        c["temps_us"].append(int(l["temps_us"]))
        c["justes"].append(int(l["justes"]))
        c["nb_images"].append(int(l["nb_images"]))
        c["courant_mA"].append(float(l["courant_mA"]) if l.get("courant_mA") else None)
    for c in cartes.values():
        ordre = sorted(range(len(c["freq_MHz"])), key=lambda i: c["freq_MHz"][i])
        for k in c:
            c[k] = [c[k][i] for i in ordre]
    return cartes


# Couleurs fixes par carte (dans l'ordre), texte et grille discrets
COULEURS = ["#257de0", "#f47230", "#00b894", "#f2a600", "#6a4ce2"]
TEXTE = "#191919"
TEXTE_2 = "#666666"
GRILLE = "#e6e6e6"

DOSSIER = "graphes"


def style(ax, titre, xlabel, ylabel):
    ax.set_title(titre, loc="left", fontsize=13, color=TEXTE, pad=12)
    ax.set_xlabel(xlabel, color=TEXTE_2)
    ax.set_ylabel(ylabel, color=TEXTE_2)
    ax.grid(axis="y", color=GRILLE, linewidth=0.8)
    ax.set_axisbelow(True)
    for s in ("top", "right"):
        ax.spines[s].set_visible(False)
    for s in ("left", "bottom"):
        ax.spines[s].set_color("#bbbbbb")
    ax.tick_params(colors=TEXTE_2)


def courbe(ax, x, y, couleur, nom, etiquettes=None):
    ax.plot(x, y, color=couleur, linewidth=2, marker="o", markersize=7,
            markeredgecolor="white", markeredgewidth=1.5, label=nom, zorder=3)
    if etiquettes:
        for xi, yi, t in zip(x, y, etiquettes):
            ax.annotate(t, (xi, yi), textcoords="offset points", xytext=(0, 10),
                        ha="center", fontsize=9, color=TEXTE)


def finir(fig, ax, nom_fichier, n_series):
    if n_series > 1:
        ax.legend(frameon=False, labelcolor=TEXTE)
    fig.tight_layout()
    chemin = os.path.join(DOSSIER, nom_fichier)
    fig.savefig(chemin, dpi=150)
    plt.close(fig)
    print("  ", chemin)


def tracer(resultats):
    os.makedirs(DOSSIER, exist_ok=True)
    cartes = list(resultats.items())
    n = len(cartes)
    print("Graphes generes :")

    # 1. Temps par inference en fonction de la frequence
    fig, ax = plt.subplots(figsize=(8, 5))
    for i, (nom, r) in enumerate(cartes):
        ms = [t / 1000 for t in r["temps_us"]]
        courbe(ax, r["freq_MHz"], ms, COULEURS[i], nom,
               [f"{v:.1f} ms" for v in ms] if n == 1 else None)
    style(ax, "Temps d'une inference selon la frequence", "Frequence CPU (MHz)", "Temps (ms)")
    ax.set_ylim(bottom=0)
    finir(fig, ax, "1_temps_vs_frequence.png", n)

    # 2. Acceleration par rapport a la frequence la plus basse, avec la droite ideale
    fig, ax = plt.subplots(figsize=(8, 5))
    for i, (nom, r) in enumerate(cartes):
        f0, t0 = r["freq_MHz"][0], r["temps_us"][0]
        acc = [t0 / t for t in r["temps_us"]]
        courbe(ax, r["freq_MHz"], acc, COULEURS[i], nom,
               [f"x{v:.1f}" for v in acc] if n == 1 else None)
        ideal = [f / f0 for f in r["freq_MHz"]]
        ax.plot(r["freq_MHz"], ideal, color=TEXTE_2, linewidth=1.2, linestyle="--", zorder=2)
        ax.annotate("ideal (proportionnel)", (r["freq_MHz"][-1], ideal[-1]),
                    textcoords="offset points", xytext=(-5, 8), ha="right",
                    fontsize=9, color=TEXTE_2)
    style(ax, "Acceleration par rapport a la plus basse frequence",
          "Frequence CPU (MHz)", "Acceleration (x fois)")
    ax.set_ylim(bottom=0)
    finir(fig, ax, "2_acceleration_vs_frequence.png", n)

    # 3. Cycles par inference : effet des etats d'attente de la flash
    fig, ax = plt.subplots(figsize=(8, 5))
    for i, (nom, r) in enumerate(cartes):
        mc = [c / 1e6 for c in r["cycles"]]
        courbe(ax, r["freq_MHz"], mc, COULEURS[i], nom,
               [f"{v:.3f} M" for v in mc] if n == 1 else None)
    style(ax, "Cycles par inference (cout des etats d'attente de la flash)",
          "Frequence CPU (MHz)", "Cycles (millions)")
    finir(fig, ax, "3_cycles_vs_frequence.png", n)

    # 4. Precision : barres par frequence
    fig, ax = plt.subplots(figsize=(8, 5))
    largeur = 0.8 / n
    toutes = sorted({f for _, r in cartes for f in r["freq_MHz"]})   # les cartes n'ont pas toutes les memes frequences
    for i, (nom, r) in enumerate(cartes):
        pos = [toutes.index(f) + (i - (n - 1) / 2) * largeur for f in r["freq_MHz"]]
        pct = [100 * j / t for j, t in zip(r["justes"], r["nb_images"])]
        barres = ax.bar(pos, pct, width=largeur * 0.9, color=COULEURS[i], label=nom, zorder=3)
        for b, j, t in zip(barres, r["justes"], r["nb_images"]):
            ax.annotate(f"{j}/{t}", (b.get_x() + b.get_width() / 2, b.get_height()),
                        textcoords="offset points", xytext=(0, 4), ha="center",
                        fontsize=9, color=TEXTE)
    ax.set_xticks(range(len(toutes)), [str(f) for f in toutes])
    style(ax, "Precision selon la frequence", "Frequence CPU (MHz)", "Bonnes reponses (%)")
    ax.set_ylim(0, 100)
    finir(fig, ax, "4_precision_vs_frequence.png", n)

    # 5 et 6. Courant et energie (seulement si mesures)
    avec_courant = [(i, nom, r) for i, (nom, r) in enumerate(cartes)
                    if r["courant_mA"] and all(v is not None for v in r["courant_mA"])]
    if avec_courant:
        fig, ax = plt.subplots(figsize=(8, 5))
        for i, nom, r in avec_courant:
            courbe(ax, r["freq_MHz"], r["courant_mA"], COULEURS[i], nom,
                   [f"{v:.1f} mA" for v in r["courant_mA"]] if len(avec_courant) == 1 else None)
        style(ax, "Courant pendant l'inference", "Frequence CPU (MHz)", "Courant (mA)")
        ax.set_ylim(bottom=0)
        finir(fig, ax, "5_courant_vs_frequence.png", len(avec_courant))

        fig, ax = plt.subplots(figsize=(8, 5))
        for i, nom, r in avec_courant:
            # E (mJ) = V x I (A) x t (s) x 1000
            e_mj = [TENSION_V * (ma / 1000) * (us / 1e6) * 1000
                    for ma, us in zip(r["courant_mA"], r["temps_us"])]
            courbe(ax, r["freq_MHz"], e_mj, COULEURS[i], nom,
                   [f"{v:.2f} mJ" for v in e_mj] if len(avec_courant) == 1 else None)
        style(ax, "Energie d'une inference", "Frequence CPU (MHz)", "Energie (mJ)")
        ax.set_ylim(bottom=0)
        finir(fig, ax, "6_energie_vs_frequence.png", len(avec_courant))
    else:
        print("   (courant et energie : remplis 'courant_mA' pour les generer)")


def main():
    p = argparse.ArgumentParser(description="Graphes du benchmark IA STM32")
    src = p.add_mutually_exclusive_group(required=True)
    src.add_argument("--port", help="port serie de la carte, ex. COM3 ou /dev/ttyACM0")
    src.add_argument("--fichier", help="fichier texte avec la sortie du terminal")
    src.add_argument("--graphes-seulement", action="store_true",
                     help="refaire les graphes depuis resultats.csv")
    p.add_argument("--carte", help="nom de la carte, ex. F446, U5, N6")
    p.add_argument("--baud", type=int, default=115200)
    p.add_argument("--courant", help="courants en mA, une valeur par frequence, ex. 5.1,9.8,17")
    a = p.parse_args()

    lignes_csv = charger_csv()

    if not a.graphes_seulement:
        if not a.carte:
            p.error("--carte est obligatoire avec --port ou --fichier")
        mesures = lire_port_serie(a.port, a.baud) if a.port else lire_fichier(a.fichier)
        if not mesures:
            sys.exit("Aucun resultat trouve : la sortie doit contenir les lignes "
                     "'--- 16 MHz ---' et '11/24 justes, ... cycles, ... us'.")
        courants = [float(v) for v in a.courant.split(",")] if a.courant else []
        if courants and len(courants) != len(mesures):
            sys.exit(f"--courant : {len(courants)} valeurs pour {len(mesures)} frequences.")

        # remplace les anciennes mesures de cette carte
        lignes_csv = [l for l in lignes_csv if l["carte"] != a.carte]
        for i, m in enumerate(mesures):
            lignes_csv.append({"carte": a.carte, **m,
                               "courant_mA": courants[i] if courants else ""})
        enregistrer_csv(lignes_csv)

        print(f"\n{a.carte} : {len(mesures)} frequences lues, enregistrees dans {FICHIER_CSV}")
        print(f"{'MHz':>5} {'cycles':>10} {'temps (us)':>11} {'justes':>7}")
        for m in mesures:
            print(f"{m['freq_MHz']:>5} {m['cycles']:>10} {m['temps_us']:>11} "
                  f"{m['justes']:>4}/{m['nb_images']}")

    if not lignes_csv:
        sys.exit("resultats.csv est vide : lis d'abord une sortie avec --port ou --fichier.")
    print()
    tracer(regrouper(lignes_csv))


if __name__ == "__main__":
    main()
