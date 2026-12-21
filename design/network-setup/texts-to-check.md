# Texts to check: NETWORK screen and setup portal

Proposed wording in the six languages. Mark what you want changed; nothing is built before your OK.
`%s` and `%d` are replaced by a name or a number, `{ssid}`, `{ip}`, `{tz}` likewise.

## NETWORK screen (device)

| Key | EN | DE | FR | IT | NL | ES |
|---|---|---|---|---|---|---|
| `NETWORK` | NETWORK | NETZWERK | RÉSEAU | RETE | NETWERK | RED |
| `WIFI_TITLE` | WI-FI | WLAN | WI-FI | WI-FI | WIFI | WI-FI |
| `NET_NAME` | Network | Netzwerk | Réseau | Rete | Netwerk | Red |
| `STATUS` | Status | Status | État | Stato | Status | Estado |
| `CONNECTED` | connected | verbunden | connecté | connesso | verbonden | conectado |
| `NOT_CONNECTED` | not connected | nicht verbunden | non connecté | non connesso | niet verbonden | no conectado |
| `WIFI_OFF` | off | aus | désactivé | disattivato | uit | desactivado |
| `NOT_SET` | not set | nicht eingerichtet | non configuré | non configurata | niet ingesteld | sin configurar |
| `SETUP` | SETUP | EINRICHTUNG | CONFIGURATION | CONFIGURAZIONE | CONFIGURATIE | CONFIGURACIÓN |
| `START` | START | STARTEN | DÉMARRER | AVVIA | STARTEN | INICIAR |
| `STOP` | STOP | BEENDEN | ARRÊTER | FERMA | STOPPEN | DETENER |
| `SETUP_HINT` | Change all settings from a phone or a computer. | Alle Einstellungen mit Handy oder Computer ändern. | Modifier tous les réglages depuis un téléphone ou un ordinateur. | Modificare tutte le impostazioni da telefono o computer. | Alle instellingen wijzigen met een telefoon of computer. | Cambiar todos los ajustes desde un teléfono u ordenador. |
| `SETUP_HINT2` | START opens the Wi-Fi %s for 10 minutes. | STARTEN öffnet das WLAN %s für 10 Minuten. | DÉMARRER ouvre le Wi-Fi %s pendant 10 minutes. | AVVIA apre il Wi-Fi %s per 10 minuti. | STARTEN opent de wifi %s gedurende 10 minuten. | INICIAR abre la Wi-Fi %s durante 10 minutos. |
| `JOIN` | Join this Wi-Fi | Mit diesem WLAN verbinden | Rejoindre ce Wi-Fi | Collegarsi a questo Wi-Fi | Met deze wifi verbinden | Conectarse a esta Wi-Fi |
| `PASSWORD` | Password | Passwort | Mot de passe | Password | Wachtwoord | Contraseña |
| `OPEN` | Open | Öffnen | Ouvrir | Aprire | Openen | Abrir |
| `CLOSES_IN` | Closes in %d min | Endet in %d Min. | Fermeture dans %d min | Si chiude tra %d min | Sluit over %d min | Se cierra en %d min |
| `OPERATION` | OPERATION | BETRIEB | FONCTIONNEMENT | FUNZIONAMENTO | WERKING | FUNCIONAMIENTO |
| `MODE_ROW` | Mode | Modus | Mode | Modalità | Modus | Modo |
| `MODE_BRIDGE` | bridge | Bridge | bridge | bridge | bridge | bridge |
| `MODE_CLIENT` | remote client | Remote-Client | client distant | client remoto | externe client | cliente remoto |
| `TIME_ROW` | Time from | Uhrzeit von | Heure de | Ora da | Tijd van | Hora de |
| `TIME_INTERNET` | internet | Internet | internet | internet | internet | internet |
| `TIME_UNIT` | ventilation unit | Lüftungsgerät | unité de ventilation | unità di ventilazione | ventilatie-unit | unidad de ventilación |
| `TIME_NONE` | -- | -- | -- | -- | -- | -- |
| `OFF_TITLE` | Turn Wi-Fi off? | WLAN ausschalten? | Désactiver le Wi-Fi ? | Disattivare il Wi-Fi? | Wifi uitschakelen? | ¿Desactivar la Wi-Fi? |
| `OFF_BODY` | Time and date then come from the ventilation unit (no internet time). No Home Assistant (MQTT), no web log, no update over Wi-Fi. | Uhrzeit und Datum kommen dann vom Lüftungsgerät (keine Internetzeit). Kein Home Assistant (MQTT), kein Web-Log, kein Update über WLAN. | L'heure et la date viennent alors de l'unité de ventilation (pas d'heure internet). Pas de Home Assistant (MQTT), pas de journal web, pas de mise à jour par Wi-Fi. | Ora e data vengono allora dall'unità di ventilazione (nessuna ora da internet). Niente Home Assistant (MQTT), niente log web, nessun aggiornamento via Wi-Fi. | Tijd en datum komen dan van de ventilatie-unit (geen internettijd). Geen Home Assistant (MQTT), geen weblog, geen update via wifi. | La hora y la fecha vienen entonces de la unidad de ventilación (sin hora de internet). Sin Home Assistant (MQTT), sin registro web, sin actualización por Wi-Fi. |
| `CANCEL` | CANCEL | ABBRECHEN | ANNULER | ANNULLA | ANNULEREN | CANCELAR |
| `TURN_OFF` | TURN OFF | AUSSCHALTEN | DÉSACTIVER | DISATTIVA | UITSCHAKELEN | DESACTIVAR |
| `CLIENT_TITLE` | Wi-Fi stays on | WLAN bleibt an | Le Wi-Fi reste actif | Il Wi-Fi resta attivo | Wifi blijft aan | La Wi-Fi sigue activa |
| `CLIENT_BODY` | A remote client gets everything over Wi-Fi (MQTT). The mode is changed in the setup portal. | Ein Remote-Client bekommt alles über WLAN (MQTT). Der Modus wird im Einrichtungsportal geändert. | Un client distant reçoit tout par Wi-Fi (MQTT). Le mode se change dans le portail de configuration. | Un client remoto riceve tutto via Wi-Fi (MQTT). La modalità si cambia nel portale di configurazione. | Een externe client krijgt alles via wifi (MQTT). De modus wijzigt u in het configuratieportaal. | Un cliente remoto lo recibe todo por Wi-Fi (MQTT). El modo se cambia en el portal de configuración. |
| `OK` | OK | OK | OK | OK | OK | OK |

Also on the device: the SETTINGS screen's note "Dimming is switched off in secrets.h" would become
"Dimming is switched off in the setup portal" (and its five translations).

## Setup portal (web page)

| Key | EN | DE | FR | IT | NL | ES |
|---|---|---|---|---|---|---|
| `setup` | Setup | Einrichtung | Configuration | Configurazione | Configuratie | Configuración |
| `board_touch` | Touch display | Touch-Display | Écran tactile | Display touch | Touchscreen | Pantalla táctil |
| `board_box` | Bridge box | Bridge-Box | Boîtier bridge | Box bridge | Bridge-box | Caja bridge |
| `chip_wifi` | Wi-Fi: {ssid} | WLAN: {ssid} | Wi-Fi : {ssid} | Wi-Fi: {ssid} | Wifi: {ssid} | Wi-Fi: {ssid} |
| `chip_setup` | Setup Wi-Fi | Einrichtungs-WLAN | Wi-Fi de configuration | Wi-Fi di configurazione | Configuratie-wifi | Wi-Fi de configuración |
| `chip_wifi_off` | Wi-Fi off | WLAN aus | Wi-Fi désactivé | Wi-Fi disattivato | Wifi uit | Wi-Fi desactivada |
| `chip_mqtt_ok` | MQTT connected | MQTT verbunden | MQTT connecté | MQTT connesso | MQTT verbonden | MQTT conectado |
| `chip_mqtt_no` | MQTT not connected | MQTT nicht verbunden | MQTT non connecté | MQTT non connesso | MQTT niet verbonden | MQTT no conectado |
| `chip_time_net` | Time: internet | Uhrzeit: Internet | Heure : internet | Ora: internet | Tijd: internet | Hora: internet |
| `chip_time_unit` | Time: ventilation unit | Uhrzeit: Lüftungsgerät | Heure : unité de ventilation | Ora: unità di ventilazione | Tijd: ventilatie-unit | Hora: unidad de ventilación |
| `sec_wifi` | Wi-Fi | WLAN | Wi-Fi | Wi-Fi | Wifi | Wi-Fi |
| `use_wifi` | Use Wi-Fi | WLAN verwenden | Utiliser le Wi-Fi | Usare il Wi-Fi | Wifi gebruiken | Usar Wi-Fi |
| `wifi_off_warn` | Without Wi-Fi, time and date come from the ventilation unit (no internet time). No Home Assistant (MQTT), no web log, no update over Wi-Fi. Wi-Fi is switched on again on the NETWORK screen of the device. | Ohne WLAN kommen Uhrzeit und Datum vom Lüftungsgerät (keine Internetzeit). Kein Home Assistant (MQTT), kein Web-Log, kein Update über WLAN. Das WLAN wird auf der Seite NETZWERK des Geräts wieder eingeschaltet. | Sans Wi-Fi, l'heure et la date viennent de l'unité de ventilation (pas d'heure internet). Pas de Home Assistant (MQTT), pas de journal web, pas de mise à jour par Wi-Fi. Le Wi-Fi se réactive sur l'écran RÉSEAU de l'appareil. | Senza Wi-Fi, ora e data vengono dall'unità di ventilazione (nessuna ora da internet). Niente Home Assistant (MQTT), niente log web, nessun aggiornamento via Wi-Fi. Il Wi-Fi si riattiva nella schermata RETE del dispositivo. | Zonder wifi komen tijd en datum van de ventilatie-unit (geen internettijd). Geen Home Assistant (MQTT), geen weblog, geen update via wifi. Wifi schakelt u weer in op het scherm NETWERK van het toestel. | Sin Wi-Fi, la hora y la fecha vienen de la unidad de ventilación (sin hora de internet). Sin Home Assistant (MQTT), sin registro web, sin actualización por Wi-Fi. La Wi-Fi se vuelve a activar en la pantalla RED del dispositivo. |
| `network` | Network | Netzwerk | Réseau | Rete | Netwerk | Red |
| `choose` | Choose a network | Netzwerk wählen | Choisir un réseau | Scegliere una rete | Kies een netwerk | Elegir una red |
| `other_net` | Other network… | Anderes Netzwerk… | Autre réseau… | Altra rete… | Ander netwerk… | Otra red… |
| `net_name` | Network name | Netzwerkname | Nom du réseau | Nome della rete | Netwerknaam | Nombre de la red |
| `scan` | Search again | Erneut suchen | Rechercher | Cerca di nuovo | Opnieuw zoeken | Buscar de nuevo |
| `scanning` | Searching… | Suche… | Recherche… | Ricerca… | Zoeken… | Buscando… |
| `password` | Password | Passwort | Mot de passe | Password | Wachtwoord | Contraseña |
| `pass_saved` | Saved. Leave empty to keep it. | Gespeichert. Leer lassen, um es zu behalten. | Enregistré. Laisser vide pour le garder. | Salvata. Lasciare vuoto per mantenerla. | Opgeslagen. Leeg laten om het te behouden. | Guardada. Dejar vacío para conservarla. |
| `pass_short` | At least 8 characters. | Mindestens 8 Zeichen. | Au moins 8 caractères. | Almeno 8 caratteri. | Minstens 8 tekens. | Al menos 8 caracteres. |
| `show` | Show | Zeigen | Afficher | Mostra | Tonen | Mostrar |
| `hide` | Hide | Verbergen | Masquer | Nascondi | Verbergen | Ocultar |
| `sec_mode` | Operating mode | Betriebsart | Mode de fonctionnement | Modalità di funzionamento | Bedrijfsmodus | Modo de funcionamiento |
| `mode_bridge` | Bridge | Bridge | Bridge | Bridge | Bridge | Bridge |
| `mode_bridge_d` | Connected to the ventilation unit by cable (CAN). Controls it directly and shares its data over MQTT. | Per Kabel (CAN) mit dem Lüftungsgerät verbunden. Steuert es direkt und gibt seine Daten über MQTT weiter. | Relié à l'unité de ventilation par câble (CAN). La commande directement et partage ses données par MQTT. | Collegato all'unità di ventilazione via cavo (CAN). La comanda direttamente e ne condivide i dati via MQTT. | Met een kabel (CAN) verbonden met de ventilatie-unit. Bedient die rechtstreeks en deelt de gegevens via MQTT. | Conectado por cable (CAN) a la unidad de ventilación. La controla directamente y comparte sus datos por MQTT. |
| `mode_client` | Remote client | Remote-Client | Client distant | Client remoto | Externe client | Cliente remoto |
| `mode_client_d` | No cable to the unit. Shows and controls it over MQTT, through a bridge. Needs Wi-Fi and MQTT. | Kein Kabel zum Gerät. Zeigt und steuert es über MQTT, über eine Bridge. Braucht WLAN und MQTT. | Pas de câble vers l'unité. L'affiche et la commande par MQTT, via un bridge. Nécessite le Wi-Fi et MQTT. | Nessun cavo verso l'unità. La mostra e la comanda via MQTT, tramite un bridge. Richiede Wi-Fi e MQTT. | Geen kabel naar de unit. Toont en bedient die via MQTT, via een bridge. Heeft wifi en MQTT nodig. | Sin cable a la unidad. La muestra y la controla por MQTT, a través de un bridge. Necesita Wi-Fi y MQTT. |
| `mode_restart` | Changing the mode restarts the device. | Ein Wechsel der Betriebsart startet das Gerät neu. | Changer de mode redémarre l'appareil. | Cambiare modalità riavvia il dispositivo. | Bij een andere modus start het toestel opnieuw. | Cambiar de modo reinicia el dispositivo. |
| `sec_mqtt` | MQTT / Home Assistant | MQTT / Home Assistant | MQTT / Home Assistant | MQTT / Home Assistant | MQTT / Home Assistant | MQTT / Home Assistant |
| `use_mqtt` | Use MQTT | MQTT verwenden | Utiliser MQTT | Usare MQTT | MQTT gebruiken | Usar MQTT |
| `server` | Server | Server | Serveur | Server | Server | Servidor |
| `server_ph` | Address or name | Adresse oder Name | Adresse ou nom | Indirizzo o nome | Adres of naam | Dirección o nombre |
| `port` | Port | Port | Port | Porta | Poort | Puerto |
| `user` | User | Benutzer | Utilisateur | Utente | Gebruiker | Usuario |
| `prefix` | Topic prefix | Topic-Präfix | Préfixe des topics | Prefisso dei topic | Topic-prefix | Prefijo de los topics |
| `prefix_hint` | Bridge and remote client use the same prefix. | Bridge und Remote-Client verwenden dasselbe Präfix. | Le bridge et le client distant utilisent le même préfixe. | Bridge e client remoto usano lo stesso prefisso. | Bridge en externe client gebruiken dezelfde prefix. | El bridge y el cliente remoto usan el mismo prefijo. |
| `sec_time` | Time | Uhrzeit | Heure | Ora | Tijd | Hora |
| `tz` | Time zone | Zeitzone | Fuseau horaire | Fuso orario | Tijdzone | Zona horaria |
| `tz_this` | Use the time zone of this phone or computer: {tz} | Zeitzone dieses Handys oder Computers verwenden: {tz} | Utiliser le fuseau de ce téléphone ou ordinateur : {tz} | Usare il fuso di questo telefono o computer: {tz} | Tijdzone van deze telefoon of computer gebruiken: {tz} | Usar la zona de este teléfono u ordenador: {tz} |
| `tz_other` | Other (POSIX text) | Andere (POSIX-Text) | Autre (texte POSIX) | Altro (testo POSIX) | Andere (POSIX-tekst) | Otra (texto POSIX) |
| `tz_hint` | Internet time needs Wi-Fi. Without it the screen shows the clock of the ventilation unit. | Die Internetzeit braucht WLAN. Ohne WLAN zeigt das Display die Uhr des Lüftungsgeräts. | L'heure internet nécessite le Wi-Fi. Sans lui, l'écran affiche l'horloge de l'unité de ventilation. | L'ora da internet richiede il Wi-Fi. Senza, il display mostra l'orologio dell'unità di ventilazione. | Internettijd heeft wifi nodig. Zonder wifi toont het scherm de klok van de ventilatie-unit. | La hora de internet necesita Wi-Fi. Sin ella, la pantalla muestra el reloj de la unidad de ventilación. |
| `sec_screen` | Screen | Display | Écran | Display | Scherm | Pantalla |
| `language` | Language | Sprache | Langue | Lingua | Taal | Idioma |
| `dimming` | Dimming | Dimmen | Variation de luminosité | Regolazione luminosità | Dimmen | Atenuación |
| `dimming_hint` | Rev 3 boards need the dimming modification (two resistors). | Rev-3-Boards brauchen den Dimm-Umbau (zwei Widerstände). | Les cartes Rev 3 nécessitent la modification (deux résistances). | Le schede Rev 3 richiedono la modifica (due resistenze). | Rev 3-borden hebben de dim-aanpassing nodig (twee weerstanden). | Las placas Rev 3 necesitan la modificación (dos resistencias). |
| `brightness` | Brightness | Helligkeit | Luminosité | Luminosità | Helderheid | Brillo |
| `night` | Night mode | Nachtmodus | Mode nuit | Modalità notte | Nachtmodus | Modo noche |
| `night_from` | Screen off from | Display aus von | Écran éteint de | Display spento da | Scherm uit van | Pantalla apagada desde |
| `night_until` | until | bis | à | a | tot | hasta |
| `night_always` | Screen always off, a touch wakes it | Display immer aus, eine Berührung weckt es | Écran toujours éteint, un appui le réveille | Display sempre spento, un tocco lo riattiva | Scherm altijd uit, een aanraking wekt het | Pantalla siempre apagada, un toque la despierta |
| `wake` | Stays on after a touch | Bleibt an nach einer Berührung | Reste allumé après un appui | Resta acceso dopo un tocco | Blijft aan na een aanraking | Sigue encendida tras un toque |
| `seconds` | seconds | Sekunden | secondes | secondi | seconden | segundos |
| `filter` | Filter warning | Filterwarnung | Alerte filtres | Avviso filtri | Filterwaarschuwing | Aviso de filtros |
| `filter_unit` | days before the change | Tage vor dem Wechsel | jours avant le changement | giorni prima del cambio | dagen voor het vervangen | días antes del cambio |
| `sec_device` | Device | Gerät | Appareil | Dispositivo | Toestel | Dispositivo |
| `log_link` | Web log and firmware update | Web-Log und Firmware-Update | Journal web et mise à jour du firmware | Log web e aggiornamento firmware | Weblog en firmware-update | Registro web y actualización de firmware |
| `restart` | Restart | Neu starten | Redémarrer | Riavvia | Opnieuw starten | Reiniciar |
| `erase` | Erase all settings | Alle Einstellungen löschen | Effacer tous les réglages | Cancella tutte le impostazioni | Alle instellingen wissen | Borrar todos los ajustes |
| `save` | Save | Speichern | Enregistrer | Salva | Opslaan | Guardar |
| `msg_joining` | Saved. Connecting to {ssid}… | Gespeichert. Verbinde mit {ssid}… | Enregistré. Connexion à {ssid}… | Salvato. Connessione a {ssid}… | Opgeslagen. Verbinden met {ssid}… | Guardado. Conectando a {ssid}… |
| `msg_joined` | Connected to {ssid}. The device is now at {ip}. Put this phone back on {ssid} to reach it. | Mit {ssid} verbunden. Das Gerät ist jetzt unter {ip} erreichbar. Dieses Handy wieder mit {ssid} verbinden. | Connecté à {ssid}. L'appareil est maintenant à l'adresse {ip}. Reconnectez ce téléphone à {ssid} pour y accéder. | Connesso a {ssid}. Il dispositivo è ora all'indirizzo {ip}. Ricollegare questo telefono a {ssid} per raggiungerlo. | Verbonden met {ssid}. Het toestel is nu bereikbaar op {ip}. Verbind deze telefoon weer met {ssid}. | Conectado a {ssid}. El dispositivo está ahora en {ip}. Vuelva a conectar este teléfono a {ssid} para acceder. |
| `msg_failed` | Could not join {ssid}. Check the password. | Verbindung mit {ssid} fehlgeschlagen. Passwort prüfen. | Connexion à {ssid} impossible. Vérifiez le mot de passe. | Impossibile collegarsi a {ssid}. Controllare la password. | Verbinden met {ssid} is mislukt. Controleer het wachtwoord. | No se pudo conectar a {ssid}. Compruebe la contraseña. |
| `msg_restart` | Saved. The device restarts. | Gespeichert. Das Gerät startet neu. | Enregistré. L'appareil redémarre. | Salvato. Il dispositivo si riavvia. | Opgeslagen. Het toestel start opnieuw. | Guardado. El dispositivo se reinicia. |
| `msg_saved` | Saved. | Gespeichert. | Enregistré. | Salvato. | Opgeslagen. | Guardado. |
| `msg_fix` | Please check the marked fields. | Bitte die markierten Felder prüfen. | Vérifiez les champs marqués. | Controllare i campi evidenziati. | Controleer de gemarkeerde velden. | Revise los campos marcados. |
| `err_required` | Needed | Erforderlich | Requis | Obbligatorio | Verplicht | Obligatorio |
| `err_port` | 1 to 65535 | 1 bis 65535 | 1 à 65535 | da 1 a 65535 | 1 tot 65535 | de 1 a 65535 |
| `err_prefix` | Letters, digits, - _ / only | Nur Buchstaben, Ziffern, - _ / | Lettres, chiffres, - _ / uniquement | Solo lettere, cifre, - _ / | Alleen letters, cijfers, - _ / | Solo letras, cifras, - _ / |
| `erase_title` | Erase all settings? | Alle Einstellungen löschen? | Effacer tous les réglages ? | Cancellare tutte le impostazioni? | Alle instellingen wissen? | ¿Borrar todos los ajustes? |
| `erase_body` | Wi-Fi, MQTT and screen settings are erased. The device restarts and opens its setup Wi-Fi. | WLAN-, MQTT- und Display-Einstellungen werden gelöscht. Das Gerät startet neu und öffnet sein Einrichtungs-WLAN. | Les réglages Wi-Fi, MQTT et écran sont effacés. L'appareil redémarre et ouvre son Wi-Fi de configuration. | Le impostazioni Wi-Fi, MQTT e display vengono cancellate. Il dispositivo si riavvia e apre il suo Wi-Fi di configurazione. | Wifi-, MQTT- en scherminstellingen worden gewist. Het toestel start opnieuw en opent zijn configuratie-wifi. | Se borran los ajustes de Wi-Fi, MQTT y pantalla. El dispositivo se reinicia y abre su Wi-Fi de configuración. |
| `restart_title` | Restart the device? | Gerät neu starten? | Redémarrer l'appareil ? | Riavviare il dispositivo? | Toestel opnieuw starten? | ¿Reiniciar el dispositivo? |
| `cancel` | Cancel | Abbrechen | Annuler | Annulla | Annuleren | Cancelar |
