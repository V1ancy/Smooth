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

VERSION = "1.8"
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
                   "rotation de phase, puis écrêtage doux à seuil incliné, seulement si nécessaire.<br/>"
                   "VST3 (Windows, macOS) et AU (macOS).",
                   ParagraphStyle("c4", parent=body, fontSize=11, leading=16, textColor=GREY)))
S.append(NextPageTemplate("main"))
S.append(PageBreak())

# ------------------------------------------------------------------ 1
P("1. À quoi sert Smooth", h1)
P("Un limiteur final travaille d'autant mieux que les crêtes qu'il reçoit sont déjà arrondies. Les crêtes les plus "
  "brèves (attaques de caisse claire, consonnes, pointes d'un kick asymétrique) l'obligent à réagir fort et vite, ce qui "
  "s'entend : le mix respire, le grave pompe, les aigus se durcissent.")
P("Smooth se place juste avant le limiteur et traite ces crêtes à sa place, d'après le concept du Gyraf G21. D'abord, une "
  "<b>rotation de phase</b> rend plus symétriques les formes d'onde déséquilibrées, ce qui abaisse leurs crêtes sans rien "
  "écrêter. Ensuite, ce qui dépasse encore le seuil est <b>écrêté en douceur</b>, avec un seuil qui peut baisser vers les "
  "aigus pour suivre la pente naturelle du spectre. Il n'y a aucune constante de temps : "
  "tout se passe à l'instant, sur ce qui dépasse.")
P("Le seuil est fixe, comme sur le G21 : seuls les passages qui l'atteignent sont touchés. Sous le seuil, rien n'est "
  "écrêté : seule la phase est modifiée, et l'écart entre couplets et refrains est conservé.", note)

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
P("<b>2.</b> Lancez le passage le plus fort du morceau et tournez le gros bouton <b>Smooth</b> jusqu'à ce que les LED "
  "de l'écran d'analyse commencent à s'allumer sur les crêtes. Les valeurs sous chaque LED indiquent combien chaque zone "
  "est rabotée. Un à deux décibels de réduction des crêtes suffisent généralement.")
P("<b>3.</b> En bas de la fenêtre, choisissez le <b>Caractère</b> de la courbe (Net, Ferme, Doux, Rond) et la <b>Pente</b> du seuil "
  "(Blanc, Rose, Rouge). Avec Tips activé, chaque bouton décrit son caractère au survol.")
P("<b>4.</b> Comparez avec <b>Bypass</b> : Gain match baisse le signal en Bypass au niveau du son lissé, pour juger le son et non le volume. "
  "Écoutez aussi <b>Delta</b> : ce qui est retiré doit rester discret, fait de claquements et de souffle, sans musique "
  "reconnaissable.")
P("<b>5.</b> Réglez ensuite votre limiteur comme d'habitude : il devrait avoir moins de travail, pomper moins et laisser "
  "le grave plus stable à volume égal.")
S.append(Spacer(1, 6))
S.append(Image(os.path.join(HERE, "interface.png"), width=170 * mm, height=170 * mm * 552 / 1120))
P("L'interface de Smooth, avec un kick, une caisse claire et du médium.", small)

# ------------------------------------------------------------------ 4
S.append(PageBreak())
P("4. Comment ça marche", h1)
P("Rotation de phase", h2)
P("Une voix, un cuivre ou un kick produisent souvent des formes d'onde asymétriques : la crête positive est bien plus haute "
  "que la négative. Un réseau fixe de filtres passe-tout, toujours actif, décale la phase des harmoniques entre elles "
  "sans changer leur niveau. L'onde devient plus symétrique et ses crêtes baissent, souvent de plusieurs décibels, sans "
  "aucune distorsion. Sur des formes déjà symétriques, le gain est nul et la perte reste faible.")
P("Écrêtage doux à seuil incliné", h2)
P("Ce qui dépasse encore le seuil est arrondi par une courbe douce, calculée à quatre fois la fréquence d'échantillonnage "
  "pour éviter tout repliement et contenir les crêtes entre les échantillons. Comme sur le G21, deux choix séparés "
  "règlent cet écrêtage. Le <b>Caractère</b> joue le rôle du sélecteur de diodes. Net et Ferme sont des courbes à coude "
  "(0,5 et 1,5 dB sous le seuil) : rien ne bouge en dessous, et au-delà les crêtes sont contenues efficacement. Doux et Rond "
  "sont des modèles de vraies diodes, comme celles du G21 : un circuit passif où des paires de diodes de types différents, "
  "chacune avec sa résistance, entrent en conduction l'une après l'autre (germanium, puis Schottky, puis silicium pour Doux ; "
  "germanium seul pour Rond). Leur courbe s'infléchit plus tôt et plus progressivement : elles apportent une légère chaleur, "
  "surtout de l'harmonique 3, en approchant du seuil, et arrondissent les crêtes avec moins d'harmoniques élevées. En contrepartie, "
  "à réglage égal elles contiennent un peu moins les pics. Elles sont calibrées pour enlever autant que les anciennes courbes "
  "au même réglage, et restent strictement neutres sur les passages calmes. La <b>Pente</b> joue le "
  "rôle du Clip Range : en Blanc, le seuil est le même partout ; en Rose, il baisse de 3 dB par octave entre 500 Hz et "
  "4 kHz ; en Rouge, de 5 dB par octave. Comme la musique contient naturellement moins d'énergie dans les aigus, chaque "
  "zone du spectre est ainsi contenue selon son propre niveau.")
P("Seule la correction est calculée et ajoutée au signal : quand rien ne dépasse, elle vaut exactement zéro et le signal "
  "direct ne subit que les filtres de phase, qui ne changent aucun niveau.")
P("Le grave, comme sur le G21", h2)
P("Avec le coupe-bas sur Off, le grave passe par le même écrêtage que le reste : il peut saturer, si c'est ce que vous cherchez. Comme écrêter le sub crée vite de la distorsion d'intermodulation, le <b>coupe-bas de détection</b> l'exclut de "
  "la détection, comme le filtre d'entrée du G21 : sous 25 ou 35 Hz, le sub ne déclenche plus l'écrêtage et passe intact. "
  "À 60 Hz, la fondamentale du kick et de la 808 est épargnée elle aussi ; à 100 Hz, tout le grave, et seuls le corps et le haut du "
  "spectre sont lissés. Le grave est séparé avant l'écrêtage puis recollé en phase, donc il reste propre. La séparation est progressive : juste au-dessus "
  "de la fréquence choisie, le lissage est partiel. Elle retarde légèrement l'extrême grave (2 à 3 ms vers 50 Hz). "
  "Ce qui passe intact revient alors au limiteur. Pour un vrai travail sur le grave (le resserrer, raccourcir sa queue, maîtriser "
  "ses résonances), il faut un outil dédié, placé en amont.")

# ------------------------------------------------------------------ 5
P("5. Référence des réglages", h1)
table([
    ["Réglage", "Plage", "Rôle"],
    ["Smooth", "Off à −18 dB (défaut −3 dB)", "Seuil fixe, en dB sous 0 dBFS. Plus on tourne vers la droite, plus le seuil descend et plus les "
                                             "crêtes sont lissées. Tout à gauche : Off. Double-clic : valeur par défaut."],
    ["Output", "−12 à +12 dB", "Gain de sortie, comme le trim du G21 : pour comparer à niveau égal ou ajuster ce qui entre dans le limiteur."],
    ["Coupe-bas", "Off, 25, 35, 60, 100 Hz", "Off : le grave est écrêté comme le reste. Sinon, séparation à 12 dB par octave avant l'écrêtage : ce qui est sous cette fréquence "
                                      "ne déclenche pas l'écrêtage et reste propre. 25 ou 35 Hz : la sub. 60 Hz : aussi la fondamentale du kick "
                                      "et de la 808. 100 Hz : tout le grave."],
    ["Caractère", "Net, Ferme, Doux (défaut), Rond", "Net et Ferme : courbes à coude, pour contenir les crêtes. Net : le plus transparent "
                                                   "sur des crêtes rares, peut durcir si le seuil est bas. Ferme : précis avec un peu de rondeur. "
                                                   "Doux et Rond : modèles de diodes (échelle germanium, Schottky, silicium ; germanium seul), "
                                                   "plus chauds et plus doux, contiennent un peu moins les pics."],
    ["Pente", "Blanc, Rose (défaut), Rouge", "Inclinaison du seuil vers les aigus : 0, −3 ou −5 dB par octave entre 500 Hz et 4 kHz."],
    ["Gain match", "Marche / arrêt", "Baisse le signal en Bypass au niveau du son lissé, pour comparer à niveau égal. Le son traité n'est jamais modifié. "
                                    "N'agit pas sur Output."],
    ["Delta", "Marche / arrêt", "N'écoute que ce que Smooth retire."],
    ["Bypass", "Marche / arrêt", "Signal d'origine, latence compensée et sans clic, baissé au niveau du son lissé si Gain match est actif. C'est aussi le bypass du DAW."],
    ["Presets, A, B, A → B", "", "Presets d'usine et comparateur à deux mémoires (le réglage en cours est mémorisé quand on bascule)."],
    ["Tips", "Marche / arrêt", "Affiche les info-bulles au survol des réglages."],
], [32 * mm, 38 * mm, 100 * mm])

# ------------------------------------------------------------------ 6
P("6. Lire l'écran d'analyse", h1)
P("L'écran ne défile pas : il montre où Smooth travaille, zone par zone. <b>Grave</b> (sous 200 Hz), <b>Médium</b> "
  "(200 Hz à 3 kHz) et <b>Aigu</b> (au-dessus de 3 kHz) ont chacune une LED et deux valeurs. La séparation en zones ne "
  "sert qu'à l'affichage : le traitement, lui, reste d'un seul tenant.")
P("La <b>LED</b> s'allume quand la zone est rabotée, d'autant plus fort que la réduction est grande (pleine intensité à "
  "3 dB). <b>Moyenne</b> donne la réduction typique des crêtes de la zone pendant qu'elle travaille, sur environ deux "
  "secondes ; elle s'efface doucement quand Smooth ne touche plus la zone. <b>Max</b> garde la plus forte réduction "
  "atteinte depuis l'ouverture ; un clic dessus la remet à zéro. Avec la pente Rose ou Rouge, l'aigu s'allume plus tôt "
  "que le grave : c'est le seuil incliné qui travaille.")
P("Les relevés en bas résument la dernière fraction de seconde. <b>Crêtes</b> donne la baisse totale des crêtes, "
  "<b>Rotation</b> la part due à la rotation de phase, <b>Écrêtage</b> la part due à l'écrêtage, et "
  "<b>Crest out</b> l'écart entre crête et niveau moyen à la sortie. Les vumètres IN et OUT affichent les crêtes d'entrée "
  "et de sortie.")

# ------------------------------------------------------------------ 7
P("7. Sur le master ou sur un bus", h1)
P("<b>Master.</b> Placez Smooth en avant-dernier, avant le limiteur. Les crêtes arrivent près de 0 dBFS : un seuil entre "
  "−1,5 et −5 dB couvre la plupart des cas. Smooth n'a pas de plafond de sortie : c'est le rôle du limiteur qui suit.")
P("<b>Bus.</b> Un bus de batterie ou de basse est souvent plus bas que le master : descendez simplement le seuil jusqu'à "
  "ce que les LED commencent à s'allumer sur les crêtes. Sur une basse ou une 808, coupez le coupe-bas si vous voulez que le sub "
  "soit arrondi lui aussi ; sur un bus de voix, préférez le caractère Rond, la pente Rouge et le coupe-bas à 35 Hz.")
P("Le seuil étant fixe, Smooth ne touche jamais aux passages calmes. Si un morceau a de grands écarts de niveau, réglez "
  "le seuil sur son passage le plus fort : les autres passeront intacts.", note)

# ------------------------------------------------------------------ 8
P("8. Presets d'usine", h1)
table([
    ["Preset", "Réglages", "Usage"],
    ["Défaut", "Seuil −3 dB, Doux, Rose", "Point de départ en mastering."],
    ["Master transparent", "Seuil −1,5 dB, Ferme, Blanc", "Juste les crêtes les plus brèves, sans couleur."],
    ["Master dense", "Seuil −5 dB, Doux, Rose", "Musique chargée, pour aider le limiteur à monter fort."],
    ["Rond et chaud", "Seuil −3,5 dB, Rond, Rouge", "Aigus arrondis, rendu plus analogique."],
    ["Bus batterie", "Seuil −8 dB, Ferme, Blanc", "Attaques arrondies sur un bus de batterie."],
    ["Bus basse / 808", "Seuil −8 dB, Doux, Rose, coupe-bas Off", "Crêtes de basse et de 808 arrondies, sub compris."],
    ["Bus voix", "Seuil −9 dB, Rond, Rouge, coupe-bas 35 Hz", "Consonnes et éclats de voix adoucis."],
], [36 * mm, 72 * mm, 62 * mm])
P("Les presets sur bus supposent un bus qui crête entre −6 et −10 dBFS : ajustez le seuil à votre niveau réel.", small)

# ------------------------------------------------------------------ 9
P("9. Caractéristiques techniques", h1)
table([
    ["Élément", "Valeur"],
    ["Formats", "VST3 (Windows, macOS universel), AU (macOS universel)"],
    ["Canaux", "Stéréo"],
    ["Latence", "32 échantillons (0,7 ms à 48 kHz), dus au seul suréchantillonnage. Elle est annoncée au DAW, qui la compense."],
    ["Suréchantillonnage", "×4 en deux étages demi-bande à phase linéaire, toujours actif, appliqué à la seule correction"],
    ["Rotation de phase", "Quatre passe-tout du deuxième ordre (150, 150, 700 et 700 Hz)"],
    ["Coupe-bas de détection", "25, 35, 60 ou 100 Hz, séparation Linkwitz-Riley du deuxième ordre (12 dB par octave) : seule la bande haute est écrêtée, et la somme des deux bandes est un passe-tout du premier ordre"],
    ["Sous le seuil", "Tant que rien n'atteint le début du coude, la correction vaut exactement zéro : seuls s'appliquent la rotation de phase et le passe-tout du coupe-bas."],
    ["Validation", "Testé à chaque compilation : tests du moteur, pluginval au niveau 10 (Windows et macOS) et validation Audio Unit d'Apple"],
], [44 * mm, 126 * mm])

# ------------------------------------------------------------------ 10
P("10. Questions fréquentes", h1)
P("<b>Smooth ne fait rien.</b> Le seuil est probablement au-dessus des crêtes : si aucune LED ne s'allume, descendez "
  "le seuil jusqu'à ce qu'elles s'allument sur les crêtes. Sur un bus faible, il faut souvent descendre à −8 dB ou plus.")
P("<b>Ça sonne dur ou grésillant.</b> Le seuil est trop bas pour ce morceau, ou le caractère Net est trop franc pour la source : "
  "remontez le seuil d'un ou deux décibels, ou passez en Doux ou en Rond, dont les diodes arrondissent sans durcir. Écoutez le Delta pour repérer ce qui gêne.")
P("<b>Les aigus sont trop contenus.</b> Passez la pente de Rouge à Rose, voire Blanc.")
P("<b>Le grave perd du poids ou grésille.</b> Passez le coupe-bas de détection à 35 Hz : le sub ne sera plus écrêté du tout. "
  "Si c'est le kick ou la 808 qui perdent leur impact, montez à 60 Hz, ou à 100 Hz pour laisser tout le grave au limiteur.")
P("<b>Pourquoi la rotation de phase n'a-t-elle pas d'interrupteur ?</b> Elle fait partie du traitement, comme un circuit "
  "fixe : elle abaisse les crêtes des sources asymétriques sans aucune distorsion, ce qui laisse moins à écrêter. Sur des "
  "formes d'onde déjà symétriques, elle peut monter légèrement les crêtes.")
P("<b>Pourquoi n'y a-t-il pas de réglages d'attaque et de relâchement ?</b> L'écrêtage est instantané, comme sur le G21, "
  "et Smooth n'a aucune constante de temps.")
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
