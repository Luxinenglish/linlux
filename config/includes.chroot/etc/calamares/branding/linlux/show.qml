/* Diaporama affiché pendant l'installation de Linlux (Calamares, API 2).
 * Tout est dessiné en QML : pas d'images à maintenir à part le logo. */
import QtQuick 2.15
import calamares.slideshow 1.0

Presentation {
    id: presentation

    // Couleurs de Linlux (les mêmes que linwm)
    readonly property color fond:     "#121830"
    readonly property color fond2:    "#1d3a5f"
    readonly property color texte:    "#c8d4f0"
    readonly property color accent:   "#5fa8e0"
    readonly property color blanc:    "#ffffff"

    Timer {
        id: minuteur
        interval: 9000
        running: presentation.activatedInCalamares
        repeat: true
        onTriggered: presentation.goToNextSlide()   // revient au début après la dernière
    }

    // Une diapo : grand titre, sous-titre, liste de points
    component Diapo: Slide {
        id: diapo
        // toute la place (le Slide de Calamares laisse des marges)
        x: 0; y: 0
        width: presentation.width; height: presentation.height
        property string titre
        property string sousTitre
        property var points: []
        property string symbole

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: presentation.fond }
                GradientStop { position: 1.0; color: presentation.fond2 }
            }
        }
        // grand symbole décoratif à droite
        Text {
            anchors.right: parent.right
            anchors.rightMargin: parent.width * 0.06
            anchors.verticalCenter: parent.verticalCenter
            text: diapo.symbole
            font.pixelSize: parent.height * 0.42
            font.bold: true
            color: presentation.accent
            opacity: 0.18
        }
        Column {
            anchors.left: parent.left
            anchors.leftMargin: parent.width * 0.07
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width * 0.68
            spacing: parent.height * 0.035

            Text {
                text: diapo.titre
                color: presentation.blanc
                font.pixelSize: Math.max(22, diapo.height * 0.085)
                font.bold: true
                wrapMode: Text.WordWrap
                width: parent.width
            }
            Rectangle { width: 64; height: 4; radius: 2; color: presentation.accent }
            Text {
                text: diapo.sousTitre
                color: presentation.texte
                font.pixelSize: Math.max(13, diapo.height * 0.045)
                wrapMode: Text.WordWrap
                width: parent.width
            }
            Repeater {
                model: diapo.points
                Row {
                    spacing: 12
                    Text { text: "›"; color: presentation.accent; font.bold: true
                           font.pixelSize: Math.max(13, diapo.height * 0.042) }
                    Text {
                        text: modelData
                        color: presentation.texte
                        font.pixelSize: Math.max(12, diapo.height * 0.038)
                        wrapMode: Text.WordWrap
                        width: diapo.width * 0.6
                    }
                }
            }
        }
    }

    Diapo {
        symbole: "L_"
        titre: "Bienvenue dans Linlux"
        sousTitre: "Installation en cours… Profite de ces quelques minutes pour découvrir ton nouveau système."
        points: [ "Basé sur Debian 13 « trixie » : stable et à jour",
                  "Entièrement en français, thème sombre partout",
                  "Tes réglages de la session live sont conservés" ]
    }
    Diapo {
        symbole: "[+]"
        titre: "linwm, le bureau maison"
        sousTitre: "Un gestionnaire de fenêtres en mosaïque : les fenêtres se rangent toutes seules."
        points: [ "Super, Super (double appui) : rechercher une appli",
                  "Super + Entrée : terminal   ·   Super + D : lanceur d'applis",
                  "Super + T : changer de disposition",
                  "Super + 1…9 : bureaux   ·   Super + Q : fermer",
                  "XFCE reste disponible sur l'écran de connexion" ]
    }
    Diapo {
        symbole: "⧉"
        titre: "Plusieurs écrans ? Aucun réglage"
        sousTitre: "Branche un écran : il s'allume tout seul, à sa meilleure résolution, avec sa propre barre."
        points: [ "Super + O : passer à l'écran suivant",
                  "Super + Maj + O : envoyer la fenêtre sur l'écran suivant",
                  "Écrans 4K : textes et curseur agrandis automatiquement",
                  "Disposition sur mesure : arandr" ]
    }
    Diapo {
        symbole: "msf"
        titre: "Outils de sécurité inclus"
        sousTitre: "Pour apprendre, tester et auditer… tes propres machines."
        points: [ "Metasploit Framework : msfconsole (base : msfdb init)",
                  "nmap, Wireshark, et tout l'écosystème Debian",
                  "Python, git, vim et les outils de développement" ]
    }
    Diapo {
        symbole: ">_"
        titre: "Claude Code intégré"
        sousTitre: "L'assistant de programmation d'Anthropic, directement dans le terminal."
        points: [ "Tape « claude » dans un terminal pour commencer",
                  "Il lit ton code, le modifie et lance des commandes",
                  "Connexion avec ton compte Claude au premier lancement" ]
    }
    Diapo {
        symbole: "♪"
        titre: "Et pour se détendre"
        sousTitre: "Les applis du quotidien sont déjà là."
        points: [ "Firefox, Discord, Spotify (avec Spicetify)",
                  "Lecteur d'images, éditeur de texte, archives",
                  "Plus qu'un redémarrage et c'est parti !" ]
    }

    // Petits points de navigation en bas
    Row {
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 18
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 10
        Repeater {
            model: presentation.slides.length
            Rectangle {
                width: index === presentation.currentSlide ? 26 : 10
                height: 10; radius: 5
                color: index === presentation.currentSlide ? presentation.accent : "#3a4568"
                Behavior on width { NumberAnimation { duration: 200 } }
                MouseArea {
                    anchors.fill: parent
                    onClicked: { presentation.currentSlide = index; minuteur.restart() }
                }
            }
        }
    }

    // API 2 : Calamares appelle ces fonctions quand le diaporama apparaît / disparaît
    function onActivate() {
        presentation.activatedInCalamares = true
        presentation.currentSlide = 0
    }
    function onLeave() {
        presentation.activatedInCalamares = false
    }
}
