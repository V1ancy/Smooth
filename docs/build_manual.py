import os
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
from reportlab.lib import colors
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.enums import TA_LEFT
from reportlab.platypus import (BaseDocTemplate, PageTemplate, Frame, Paragraph, Spacer, Image,
                                Table, TableStyle, PageBreak, NextPageTemplate)
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont

HERE = os.path.dirname(os.path.abspath(__file__))
F = "/usr/share/fonts/truetype/dejavu/"
pdfmetrics.registerFont(TTFont("Body", F + "DejaVuSans.ttf"))
pdfmetrics.registerFont(TTFont("BodyB", F + "DejaVuSans-Bold.ttf"))
pdfmetrics.registerFont(TTFont("BodyI", F + "DejaVuSans-Oblique.ttf"))
pdfmetrics.registerFontFamily("Body", normal="Body", bold="BodyB", italic="BodyI", boldItalic="BodyB")

VERSION = "1.1"
ACCENT = colors.HexColor("#a5631b")
INK = colors.HexColor("#2a2927")
GREY = colors.HexColor("#6b6863")
LIGHT = colors.HexColor("#efede8")

body = ParagraphStyle("body", fontName="Body", fontSize=10.5, leading=15.5, textColor=INK, spaceAfter=7, alignment=TA_LEFT)
small = ParagraphStyle("small", parent=body, fontSize=9, leading=12.5, textColor=GREY)
h1 = ParagraphStyle("h1", fontName="BodyB", fontSize=19, leading=24, textColor=INK, spaceBefore=4, spaceAfter=10)
h2 = ParagraphStyle("h2", fontName="BodyB", fontSize=13, leading=17, textColor=ACCENT, spaceBefore=12, spaceAfter=5)
cell = ParagraphStyle("cell", parent=body, fontSize=9, leading=12, spaceAfter=0)
cellb = ParagraphStyle("cellb", parent=cell, fontName="BodyB")
note = ParagraphStyle("note", parent=body, fontSize=9.8, leading=14, backColor=LIGHT, borderPadding=(8, 10, 8, 10),
                      leftIndent=10, rightIndent=10, spaceBefore=6, spaceAfter=12)

S = []
P = lambda t, st=body: S.append(Paragraph(t, st))


def table(rows, widths):
    data = [[Paragraph(c, cellb if i == 0 else cell) for c in r] for i, r in enumerate(rows)]
    t = Table(data, colWidths=widths, repeatRows=1)
    t.setStyle(TableStyle([
        ("BACKGROUND", (0, 0), (-1, 0), colors.HexColor("#e6e2da")),
        ("VALIGN", (0, 0), (-1, -1), "TOP"),
        ("LINEBELOW", (0, 0), (-1, -1), 0.4, colors.HexColor("#d5d2cc")),
        ("TOPPADDING", (0, 0), (-1, -1), 5), ("BOTTOMPADDING", (0, 0), (-1, -1), 5),
        ("LEFTPADDING", (0, 0), (-1, -1), 6), ("RIGHTPADDING", (0, 0), (-1, -1), 6),
    ]))
    S.append(t)
    S.append(Spacer(1, 10))


# ------------------------------------------------------------------ cover
S.append(Spacer(1, 70 * mm))
S.append(Paragraph("SMOOTH", ParagraphStyle("c1", fontName="BodyB", fontSize=38, leading=44, textColor=INK)))
S.append(Paragraph("Dietcoke audio", ParagraphStyle("c2", fontName="Body", fontSize=18, leading=26, textColor=ACCENT)))
S.append(Spacer(1, 8))
S.append(Paragraph("Manuel d'utilisation — version " + VERSION, ParagraphStyle("c3", fontName="Body", fontSize=14, leading=20, textColor=GREY)))
S.append(Spacer(1, 18))
S.append(Paragraph("Lissage des crêtes avant le limiteur final, d'après le concept du Gyraf G21 :<br/>"
                   "rotation de phase, écrêtage doux à seuil incliné, grave contenu sans distorsion.<br/>"
                   "VST3 (Windows, macOS) et AU (macOS).",
                   ParagraphStyle("c4", parent=body, fontSize=11, leading=16, textColor=GREY)))
S.append(NextPageTemplate("main"))
S.append(PageBreak())

# ------------------------------------------------------------------ 1
P("1. À quoi sert Smooth", h1)
P("Un limiteur final travaille d'autant mieux que les crêtes qu'il reçoit sont déjà arrondies. Les crêtes les plus "
  "brèves (attaques de caisse claire, consonnes, pointes d'un kick asymétrique) l'obligent à réagir fort et vite, ce qui "
  "s'entend : le mix respire, le grave pompe, les aigus se durcissent.")
P("Smooth se place juste avant le limiteur et traite ces crêtes à sa place, selon le principe du Gyraf G21. D'abord, une "
  "<b>rotation de phase</b> rend plus symétriques les formes d'onde déséquilibrées, ce qui abaisse leurs crêtes sans rien "
  "écrêter. Ensuite, ce qui dépasse encore le seuil est <b>écrêté en douceur</b>, avec un seuil qui peut baisser vers les "
  "aigus pour suivre la pente naturelle du spectre. Le <b>grave</b>, lui, n'est jamais écrêté : il est contenu par un gain "
  "qui anticipe chaque crête, pour rester propre et tendu.")
P("Le seuil est fixe, comme sur le G21 : seuls les passages qui l'atteignent sont touchés. Sous le seuil, la sortie est "
  "identique au bit près à l'entrée (au retard compensé près), et l'écart entre couplets et refrains est conservé.", note)

# ------------------------------------------------------------------ 2
P("2. Installation", h1)
P("<b>Windows.</b> Copiez <i>Smooth.vst3</i> dans <i>C:\\Program Files\\Common Files\\VST3</i>, puis relancez le scan des "
  "plugins de votre DAW.")
P("<b>macOS.</b> Copiez <i>Smooth.vst3</i> dans <i>/Library/Audio/Plug-Ins/VST3</i> et <i>Smooth.component</i> (Audio Unit, "
  "pour Logic) dans <i>/Library/Audio/Plug-Ins/Components</i>. Les plugins sont universels (Apple Silicon et Intel).")
P("Le plugin n'est pas notarié par Apple. Si macOS le bloque, ouvrez le Terminal et retirez la mise en quarantaine :<br/>"
  "<font name='Body' size='9'>xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/Smooth.vst3</font><br/>"
  "<font name='Body' size='9'>xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/Components/Smooth.component</font>", note)
P("Smooth fonctionne en stéréo, à toutes les fréquences d'échantillonnage courantes (44,1 à 192 kHz). Il apparaît sous "
  "le nom <b>Smooth</b>, fabricant <b>Dietcoke audio</b>.")

# ------------------------------------------------------------------ 3
P("3. Prise en main en une minute", h1)
P("<b>1.</b> Insérez Smooth juste avant votre limiteur final (par exemple le Vintage Limiter d'Ozone), ou sur un bus.")
P("<b>2.</b> Lancez le passage le plus fort du morceau et tournez le gros bouton <b>Smooth</b> jusqu'à ce que la ligne "
  "pointillée ambre de l'écran d'analyse passe juste sous les crêtes. Les parties ambre de la forme d'onde montrent ce "
  "qui est retiré. Un à deux décibels de réduction des crêtes suffisent généralement.")
P("<b>3.</b> Choisissez le caractère avec <b>Clair</b>, <b>Équilibré</b> ou <b>Rond</b>.")
P("<b>4.</b> Comparez avec <b>Bypass</b> : Gain match compense la petite perte de niveau, pour juger le son et non le volume. "
  "Écoutez aussi <b>Delta</b> : ce qui est retiré doit rester discret, fait de claquements et de souffle, sans musique "
  "reconnaissable.")
P("<b>5.</b> Réglez ensuite votre limiteur comme d'habitude : il devrait avoir moins de travail, pomper moins et laisser "
  "le grave plus stable à volume égal.")
S.append(Spacer(1, 6))
S.append(Image(os.path.join(HERE, "interface.png"), width=170 * mm, height=170 * mm * 690 / 1120))
P("L'interface de Smooth, avec un kick, une caisse claire et du médium.", small)

# ------------------------------------------------------------------ 4
S.append(PageBreak())
P("4. Comment ça marche", h1)
P("Rotation de phase", h2)
P("Une voix, un cuivre ou un kick produisent souvent des formes d'onde asymétriques : la crête positive est bien plus haute "
  "que la négative. Un réseau de filtres passe-tout, fixe comme sur le G21, décale la phase des harmoniques entre elles "
  "sans changer leur niveau. L'onde devient plus symétrique et ses crêtes baissent, souvent de plusieurs décibels, sans "
  "aucune distorsion. Sur des formes déjà symétriques, le gain est nul et la perte reste faible.")
P("Écrêtage doux à seuil incliné", h2)
P("Ce qui dépasse encore le seuil est arrondi par une courbe douce, calculée à quatre fois la fréquence d'échantillonnage "
  "pour éviter tout repliement et contenir les crêtes entre les échantillons. Le seuil peut être incliné : en mode "
  "Équilibré, il baisse de 3 dB par octave entre 500 Hz et 4 kHz (bruit rose), et de 5 dB par octave en mode Rond (bruit "
  "rouge). Comme la musique contient naturellement moins d'énergie dans les aigus, chaque zone du spectre est ainsi "
  "contenue selon son propre niveau, et pas seulement selon celui du grave.")
P("Seule la correction est calculée et ajoutée au signal : quand rien ne dépasse, elle vaut exactement zéro et le signal "
  "direct n'est ni filtré ni modifié.")
P("Le grave contenu, sans écrêtage", h2)
P("Écrêter le grave crée beaucoup de distorsion d'intermodulation : le bas devient boueux et grésille. Smooth sépare donc "
  "le grave sous 110 Hz avec un filtre à phase linéaire, qui n'ajoute aucune rotation de phase, et le contient par un gain. "
  "Ce gain anticipe chaque crête de 10 ms et ne varie jamais plus vite que la durée d'un cycle du grave, ce qui le rend "
  "inaudible en tant que tel. Le grave reste ainsi dans la partie quasi linéaire de la courbe d'écrêtage.")
P("<b>Tight</b> resserre en plus le grave dans le temps : il raccourcit la queue des kicks et des basses qui traînent, "
  "sans toucher à l'attaque, et atténue les notes qui résonnent avec deux filtres en cloche dynamiques guidés par un banc "
  "de filtres. Tight n'agit que lorsque le grave approche le seuil.")

# ------------------------------------------------------------------ 5
P("5. Référence des réglages", h1)
table([
    ["Réglage", "Plage", "Rôle"],
    ["Smooth", "Off à −18 dB (défaut −3 dB)", "Seuil fixe, en dB sous 0 dBFS. Plus on tourne vers la droite, plus le seuil descend et plus les "
                                             "crêtes sont lissées. Tout à gauche : Off. Double-clic : valeur par défaut."],
    ["Ceiling", "−12 dB à Off (défaut −1 dB)", "Plafond de sortie, écrêté en douceur et suréchantillonné. Tout en haut : Off, par exemple sur "
                                              "un bus ou si le limiteur suit."],
    ["Output", "−12 à +12 dB", "Gain de sortie, appliqué avant le Ceiling."],
    ["Rotation de phase", "Marche / arrêt", "Rotation de phase automatique. À laisser active."],
    ["Coupe-bas", "Off, 30 Hz, 60 Hz", "Filtre à 18 dB par octave sur la détection de l'écrêtage : le sub sous cette fréquence "
                                      "ne déclenche pas l'écrêtage (il reste contenu par la bande LOW)."],
    ["LOW", "−6 à +6 dB (défaut +1,5)", "Seuil du grave (sous 110 Hz), relatif à Smooth. Valeur positive : le grave est moins contenu."],
    ["MID", "−6 à +6 dB (défaut 0)", "Seuil du médium (110 Hz à 4 kHz), relatif à Smooth."],
    ["HIGH", "−6 à +6 dB (défaut −1)", "Seuil de l'aigu (au-dessus de 4 kHz), relatif à Smooth. Valeur négative : les aigus sont "
                                      "contenus plus tôt."],
    ["Tight", "0 à 100 % (défaut 45 %)", "Raccourcit la queue du grave et atténue les résonances, sans toucher à l'attaque."],
    ["Mode", "Clair, Équilibré, Rond", "Clair : seuil plat et coude net, le plus transparent. Équilibré : seuil rose et écrêtage doux. "
                                      "Rond : seuil rouge et écrêtage arrondi, plus chaud ; le grave y est contenu un peu plus bas."],
    ["Gain match", "Marche / arrêt", "Compense lentement la perte de niveau due au lissage, pour comparer avec Bypass à niveau égal. "
                                    "N'agit pas sur Output."],
    ["Delta", "Marche / arrêt", "N'écoute que ce que Smooth retire (écrêtage, grave contenu, Tight, résonances)."],
    ["Bypass", "Marche / arrêt", "Signal d'origine, latence compensée et sans clic. C'est aussi le bypass du DAW."],
    ["Presets, A, B, A → B", "", "Presets d'usine et comparateur à deux mémoires (le réglage en cours est mémorisé quand on bascule)."],
    ["Tips", "Marche / arrêt", "Affiche les info-bulles au survol des réglages."],
], [32 * mm, 38 * mm, 100 * mm])

# ------------------------------------------------------------------ 6
P("6. Lire l'écran d'analyse", h1)
P("La forme d'onde défile sur environ quatre secondes. Le signal traité est en crème au-dessus de la ligne centrale et en "
  "gris en dessous. Ce qui a été retiré apparaît en <b>ambre</b>. La ligne pointillée ambre indique le seuil fixe. Le "
  "bandeau <b>Réduction des crêtes</b> montre, instant par instant, de combien les crêtes ont baissé (pleine hauteur : 6 dB).")
P("Les relevés en bas résument la dernière fraction de seconde. <b>Crêtes</b> donne la baisse totale des crêtes, "
  "<b>Rotation</b> la part due à la rotation de phase, <b>Écrêtage</b> la part due à l'écrêtage et au grave contenu, et "
  "<b>Crest out</b> l'écart entre crête et niveau moyen à la sortie. Les vumètres IN et OUT affichent les crêtes d'entrée "
  "et de sortie.")
P("Dans la section Avancé, les voyants <b>LOW</b>, <b>MID</b> et <b>HIGH</b> s'allument quand la bande travaille "
  "réellement : grave contenu pour LOW, écrêtage dans le médium ou dans l'aigu pour les deux autres.")

# ------------------------------------------------------------------ 7
P("7. Sur le master ou sur un bus", h1)
P("<b>Master.</b> Placez Smooth en avant-dernier, avant le limiteur. Les crêtes arrivent près de 0 dBFS : un seuil entre "
  "−1,5 et −5 dB couvre la plupart des cas. Gardez le Ceiling à −1 dB si rien ne suit, ou passez-le sur Off si le "
  "limiteur s'occupe du plafond.")
P("<b>Bus.</b> Un bus de batterie ou de basse est souvent plus bas que le master : descendez simplement le seuil jusqu'à "
  "ce que la ligne pointillée frôle les crêtes, et passez le Ceiling sur Off. Sur une basse ou une 808, montez Tight ; sur "
  "un bus de voix, préférez le mode Rond et un LOW positif.")
P("Le seuil étant fixe, Smooth ne touche jamais aux passages calmes. Si un morceau a de grands écarts de niveau, réglez "
  "le seuil sur son passage le plus fort : les autres passeront intacts.", note)

# ------------------------------------------------------------------ 8
P("8. Presets d'usine", h1)
table([
    ["Preset", "Réglages", "Usage"],
    ["Défaut", "Seuil −3 dB, Équilibré, Tight 45 %", "Point de départ en mastering."],
    ["Master transparent", "Seuil −1,5 dB, Clair, Tight 30 %", "Juste les crêtes les plus brèves, sans couleur."],
    ["Master dense", "Seuil −5 dB, Équilibré, Tight 55 %, LOW +0,5", "Musique chargée, pour aider le limiteur à monter fort."],
    ["Rond et chaud", "Seuil −3,5 dB, Rond, HIGH −0,5", "Aigus arrondis, rendu plus analogique."],
    ["Bus batterie", "Seuil −8 dB, Clair, Tight 60 %, Ceiling Off", "Attaques arrondies sur un bus de batterie."],
    ["Bus basse / 808", "Seuil −8 dB, LOW 0, Tight 75 %, coupe-bas Off, Ceiling Off", "Basse et 808 tenues et resserrées."],
    ["Bus voix", "Seuil −9 dB, Rond, LOW +3, Tight 20 %, coupe-bas 60 Hz, Ceiling Off", "Consonnes et éclats de voix adoucis."],
], [36 * mm, 72 * mm, 62 * mm])
P("Les presets sur bus supposent un bus qui crête entre −6 et −10 dBFS : ajustez le seuil à votre niveau réel.", small)

# ------------------------------------------------------------------ 9
P("9. Caractéristiques techniques", h1)
table([
    ["Élément", "Valeur"],
    ["Formats", "VST3 (Windows, macOS universel), AU (macOS universel)"],
    ["Canaux", "Stéréo"],
    ["Latence", "10 ms + 64 échantillons, soit 544 échantillons à 48 kHz et 506 à 44,1 kHz. Elle est annoncée au DAW, qui la compense."],
    ["Suréchantillonnage", "×4 en deux étages demi-bande à phase linéaire, toujours actif, appliqué à la seule correction"],
    ["Séparation du grave", "110 Hz, filtre à phase linéaire (−6 dB à 110 Hz, environ −44 dB à 200 Hz)"],
    ["Rotation de phase", "Quatre passe-tout du deuxième ordre (150, 150, 700 et 700 Hz)"],
    ["Coupe-bas de détection", "30 ou 60 Hz, Butterworth du troisième ordre (18 dB par octave)"],
    ["Neutre", "Smooth sur Off, rotation coupée, Gain match coupé et Ceiling sur Off : sortie identique à l'entrée au bit près. Sous le seuil, "
               "même chose avec tous les autres réglages."],
    ["Validation", "Testé à chaque compilation : tests du moteur, pluginval au niveau 10 (Windows et macOS) et validation Audio Unit d'Apple"],
], [44 * mm, 126 * mm])

# ------------------------------------------------------------------ 10
P("10. Questions fréquentes", h1)
P("<b>Smooth ne fait rien.</b> Le seuil est probablement au-dessus des crêtes : regardez la ligne pointillée et descendez "
  "le seuil jusqu'à ce qu'elle frôle les crêtes. Sur un bus faible, il faut souvent descendre à −8 dB ou plus.")
P("<b>Ça sonne dur ou grésillant.</b> Le seuil est trop bas pour ce morceau, ou le mode Clair est trop net pour la source : "
  "remontez le seuil d'un ou deux décibels, ou passez en Équilibré ou en Rond. Écoutez le Delta pour repérer ce qui gêne.")
P("<b>Les aigus sont trop contenus.</b> Montez HIGH, ou passez du mode Rond au mode Équilibré, voire Clair.")
P("<b>Le grave perd du poids.</b> Montez LOW ou baissez Tight. En mode Rond, le grave est contenu un peu plus tôt.")
P("<b>Pourquoi garder la rotation de phase ?</b> Elle abaisse les crêtes des sources asymétriques sans aucune distorsion, "
  "ce qui laisse moins à écrêter. Sur des formes d'onde déjà symétriques, elle peut monter légèrement les crêtes : "
  "c'est rare en musique, mais vous pouvez comparer en la coupant.")
P("<b>Pourquoi n'y a-t-il pas de réglages d'attaque et de relâchement ?</b> L'écrêtage est instantané, comme sur le G21, "
  "et les temps du grave se calent seuls sur la durée de ses cycles : un réglage manuel ne ferait que permettre de se tromper.")
P("<b>Faut-il un trim d'entrée ?</b> Non : le bouton Smooth est lui-même le seuil. Sur une source plus faible, descendez-le.")
S.append(Spacer(1, 16))
P("Smooth " + VERSION + " — Dietcoke audio, Bruxelles.", small)


# ------------------------------------------------------------------ page decoration
def cover(c, d):
    c.saveState()
    c.setFillColor(colors.HexColor("#1b1b1d"))
    c.rect(0, A4[1] - 52 * mm, A4[0], 52 * mm, fill=1, stroke=0)
    c.setFillColor(colors.HexColor("#e9a43f"))
    c.rect(0, A4[1] - 54 * mm, A4[0], 2 * mm, fill=1, stroke=0)
    c.restoreState()


def page(c, d):
    c.saveState()
    c.setFont("Body", 8.5)
    c.setFillColor(GREY)
    c.drawString(20 * mm, 12 * mm, "Smooth — Manuel")
    c.drawRightString(A4[0] - 20 * mm, 12 * mm, str(d.page))
    c.setStrokeColor(colors.HexColor("#d5d2cc"))
    c.setLineWidth(0.5)
    c.line(20 * mm, 16 * mm, A4[0] - 20 * mm, 16 * mm)
    c.restoreState()


doc = BaseDocTemplate(os.path.join(HERE, "Smooth_Manuel.pdf"), pagesize=A4,
                      leftMargin=20 * mm, rightMargin=20 * mm, topMargin=20 * mm, bottomMargin=22 * mm,
                      title="Smooth — Manuel", author="Dietcoke audio")
fr = Frame(doc.leftMargin, doc.bottomMargin, doc.width, doc.height, id="f")
doc.addPageTemplates([PageTemplate(id="cover", frames=[fr], onPage=cover),
                      PageTemplate(id="main", frames=[fr], onPage=page)])
doc.build(S)
print("ok")
