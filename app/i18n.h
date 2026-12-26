// Texte im Display in fuenf Sprachen. Gewaehlt im Menue, gespeichert in /etc/sendspin-sprache.
#pragma once
#include <cstdio>
#include <cstring>

namespace radio {

enum Lang { DE, EN, FR, ES, NL, LANGS };
inline const char* const LANG_CODE[LANGS] = {"de", "en", "fr", "es", "nl"};
inline const char* const LANG_NAME[LANGS] = {"Deutsch", "English", "Français", "Español", "Nederlands"};
inline int lang = EN;
inline const char* const LANG_FILE = "/etc/sendspin-sprache";

//     Schluessel      Deutsch, English, Français, Español, Nederlands
#define TEXTS(X)                                                                                                        \
    X(SETTINGS, "Einstellungen", "Settings", "Réglages", "Ajustes", "Instellingen")                                     \
    X(NETWORK, "Netzwerk", "Network", "Réseau", "Red", "Netwerk")                                                       \
    X(CHOOSE_WLAN, "WLAN wählen", "Choose Wi-Fi", "Choisir le Wi-Fi", "Elegir Wi-Fi", "Wifi kiezen")                    \
    X(BRIGHTNESS, "Helligkeit", "Brightness", "Luminosité", "Brillo", "Helderheid")                                     \
    X(CLOCK_THEME, "Uhr-Design", "Clock theme", "Thème de l'horloge", "Tema del reloj", "Klokthema")                  \
    X(CLOCK_COLOR, "Uhr-Farbe", "Clock color", "Couleur de l'horloge", "Color del reloj", "Klokkleur")               \
    X(THEME_CLASSIC, "Klassisch", "Classic", "Classique", "Clásico", "Klassiek")                                       \
    X(THEME_COMPACT, "Kompakt", "Compact", "Compact", "Compacto", "Compact")                                           \
    X(THEME_FOCUS, "Fokus", "Focus", "Focus", "Enfoque", "Focus")                                                      \
    X(THEME_FAT, "Fat", "Fat", "Fat", "Fat", "Fat")                                                                    \
    X(COLOR_DEFAULT, "Standard", "Default", "Standard", "Estándar", "Standaard")                                       \
    X(COLOR_RED_CHANNEL, "Rot", "Red", "Rouge", "Rojo", "Rood")                                                        \
    X(COLOR_GREEN_CHANNEL, "Grün", "Green", "Vert", "Verde", "Groen")                                                  \
    X(COLOR_BLUE_CHANNEL, "Blau", "Blue", "Bleu", "Azul", "Blauw")                                                     \
    X(SCREEN_OFF, "Display aus", "Screen off", "Écran éteint", "Apagar pantalla", "Scherm uit")                          \
    X(NEVER, "Nie", "Never", "Jamais", "Nunca", "Nooit")                                                                \
    X(LANGUAGE, "Sprache", "Language", "Langue", "Idioma", "Taal")                                                      \
    X(INFO, "Info", "Info", "Infos", "Información", "Info")                                                             \
    X(REBOOT, "Neustart", "Restart", "Redémarrer", "Reiniciar", "Herstarten")                                           \
    X(ORIGINAL, "Originaloberfläche", "Original interface", "Interface d'origine", "Interfaz original",                 \
      "Originele interface")                                                                                            \
    X(AUTOMATIC, "Automatisch", "Automatic", "Automatique", "Automático", "Automatisch")                                \
    X(REBOOT_Q, "Neu starten?", "Restart?", "Redémarrer ?", "¿Reiniciar?", "Herstarten?")                               \
    X(ORIGINAL_Q, "Original starten?", "Start original?", "Lancer l'original ?", "¿Iniciar original?",                  \
      "Origineel starten?")                                                                                             \
    X(NO, "Nein", "No", "Non", "No", "Nee")                                                                             \
    X(YES, "Ja", "Yes", "Oui", "Sí", "Ja")                                                                              \
    X(YES_UNTIL_REBOOT, "Ja, bis zum nächsten Neustart", "Yes, until next restart", "Oui, jusqu'au redémarrage",        \
      "Sí, hasta reiniciar", "Ja, tot de herstart")                                                                     \
    X(WIRED_IP, "Kabel-IP", "Wired IP", "IP filaire", "IP cable", "Kabel-IP")                                           \
    X(WIFI_IP, "WLAN-IP", "Wi-Fi IP", "IP Wi-Fi", "IP Wi-Fi", "Wifi-IP")                                                \
    X(CONNECTED, "verbunden", "connected", "connecté", "conectado", "verbonden")                                        \
    X(DISCONNECTED, "getrennt", "disconnected", "déconnecté", "desconectado", "niet verbonden")                         \
    X(NO_BATTERY, "Kein Akku", "No battery", "Pas de batterie", "Sin batería", "Geen accu")                             \
    X(BATTERY, "Akku", "Battery", "Batterie", "Batería", "Accu")                                                        \
    X(CHARGING, "lädt", "charging", "en charge", "cargando", "laadt")                                                   \
    X(MAINS, "Netzteil", "mains power", "sur secteur", "con adaptador", "netstroom")                                    \
    X(SEARCHING, "Suche Netze ...", "Searching ...", "Recherche ...", "Buscando ...", "Zoeken ...")                     \
    X(NO_NETWORKS, "Keine Netze gefunden", "No networks found", "Aucun réseau trouvé", "No hay redes",                  \
      "Geen netwerken gevonden")                                                                                        \
    X(CONNECTED_TO, "Verbunden mit", "Connected to", "Connecté à", "Conectado a", "Verbonden met")                      \
    X(FAILED, "Verbindung fehlgeschlagen", "Connection failed", "Échec de la connexion", "Error de conexión",           \
      "Verbinden mislukt")                                                                                              \
    X(CONNECTING_TO, "Verbinde mit", "Connecting to", "Connexion à", "Conectando a", "Verbinden met")                   \
    X(PASSWORD_HINT, "Passwort (mind. 8 Zeichen):", "Password (min. 8 characters):",                                    \
      "Mot de passe (8 car. min.) :", "Contraseña (mín. 8):", "Wachtwoord (min. 8 tekens):")                            \
    X(SPACE, "Leerzeichen", "Space", "Espace", "Espacio", "Spatie")                                                     \
    X(CONNECT, "Verbinden", "Connect", "Connecter", "Conectar", "Verbinden")                                            \
    X(DELETE, "Löschen", "Delete", "Effacer", "Borrar", "Wissen")                                                       \
    X(WHEEL_HINT, "Rad: Zeichen  -  Pfeil: löschen", "Wheel: letter  -  Arrow: delete",                                 \
      "Molette : lettre - Flèche : effacer", "Rueda: letra  -  Flecha: borrar", "Wiel: teken  -  Pijl: wissen")         \
    X(PRESS, "drücken", "press", "appuyez", "pulse", "druk")                                                            \
    X(MUTED_TOAST, "Stumm", "Muted", "Muet", "Silencio", "Gedempt")                                                     \
    X(SOUND_ON, "Ton an", "Sound on", "Son activé", "Sonido activado", "Geluid aan")                                    \
    X(MUTE_BADGE, "stumm", "muted", "muet", "mudo", "stil")                                                             \
    X(BELL, "Glocke", "Bell", "Cloche", "Campana", "Bel")                                                               \
    X(KEY, "Taste", "Key", "Touche", "Tecla", "Toets")                                                                  \
    X(SHUFFLE, "Zufall", "Shuffle", "Aléatoire", "Aleatorio", "Willekeurig")                                            \
    X(REPEAT, "Wiederholen", "Repeat", "Répéter", "Repetir", "Herhalen")                                                \
    X(ON, "an", "on", "oui", "sí", "aan")                                                                               \
    X(OFF, "aus", "off", "non", "no", "uit")                                                                            \
    X(ALL, "alle", "all", "tout", "todo", "alles")                                                                      \
    X(TRACK, "Titel", "track", "titre", "pista", "nummer")

enum class T {
#define X(k, ...) k,
    TEXTS(X)
#undef X
};

inline const char* tr(T t) {
    static const char* const table[][LANGS] = {
#define X(k, de, en, fr, es, nl) {de, en, fr, es, nl},
        TEXTS(X)
#undef X
    };
    return table[int(t)][lang];
}

inline void load_lang() {
    char code[8] = "";
    if (FILE* f = fopen(LANG_FILE, "r")) {
        if (fscanf(f, "%7s", code) != 1) code[0] = 0;
        fclose(f);
    }
    for (int i = 0; i < LANGS; i++)
        if (strcmp(code, LANG_CODE[i]) == 0) lang = i;
}

inline void set_lang(int i) {
    lang = i;
    if (FILE* f = fopen(LANG_FILE, "w")) {
        fprintf(f, "%s\n", LANG_CODE[i]);
        fclose(f);
    }
}

}  // namespace radio
