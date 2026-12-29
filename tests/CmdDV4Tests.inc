// v4 (2026-12-29): Cmd+D en la Playlist — el punto que la verificación en vivo del build v3 en la Mac de Mauricio
// dejó abierto. En pantalla, con un clip seleccionado en la Playlist («Drums · clip 1», herramienta Select), Cmd+D
// no duplicó en 3 intentos y el contador quedó en «Clips de pista (1)»; el envío remoto de teclas reportó
// «keyboard recipient changed» en cada intento, así que la entrega de la tecla es sospechosa — pero la cadena
// completa que la tecla atraviesa hasta la operación queda fijada aquí, en el core, para que el fallo, si vuelve,
// solo pueda estar en la entrega del foco (JUCE), no en la resolución ni en la operación:
//   1. En el set Ableton (el que el Modo Lineal activa, MainComponent pone ShortcutSet::ableton cuando
//      trackonly::active()), Cmd+D en el contexto Playlist resuelve a playlist.duplicate — como en Live.
//   2. Deselect NO se queda con Cmd+D en ese set (en FL sí, y ahí está la trampa silenciosa: una Cmd+D que cayera
//      en Deselect borraría la selección sin duplicar; en el set Ableton Deselect vive en Ctrl+Shift+A).
//   3. Ninguna acción del contexto global reclama Cmd+D en ese set: si el foco interno no es la Playlist, la tecla
//      no hace nada (ni duplica ni destruye) — el comportamiento observado en la Mac es compatible con esto.
//   4. LiveKeys no intercepta Cmd+D fuera del layout Clip-launch (en lineal manda el KeyMap, no la capa Live).
//   5. La operación que playlist.duplicate dispara con loop puesto (PlaylistComponent::duplicateSelection llama a
//      noteedit::repeatTime con las fuentes seleccionadas) duplica el clip a la derecha y deja el original intacto.
// Lo que este bloque NO puede probar (app JUCE, se verifica en el build en pantalla): que el keypress llegue a
// PlaylistComponent::handleKey con el panel Playlist enfocado (workspace.getFocused() / pianoRollKeysHere()).

TEST (cmdv4_cmd_d_resolves_to_playlist_duplicate_in_the_ableton_set)
{
    using namespace lynx::keys;
    const lynx::oskeys::Platform mac { lynx::oskeys::Os::mac, lynx::oskeys::Desktop::none };
    KeyMap map (mac);
    map.setShortcutSet (ShortcutSet::ableton); // (el set que el Modo Lineal activa)
    CHECK (map.find ({ 'D', ctrl }, Context::playlist, false) == "playlist.duplicate");
    CHECK (map.find ({ 'D', ctrl }, Context::pianoRoll, false) == "pianoRoll.duplicate");
    CHECK (map.find ({ 'D', ctrl }, Context::channelRack, false) == "rack.clone");
}

TEST (cmdv4_cmd_d_is_not_deselect_and_not_global_in_the_ableton_set)
{
    using namespace lynx::keys;
    const lynx::oskeys::Platform mac { lynx::oskeys::Os::mac, lynx::oskeys::Desktop::none };
    KeyMap map (mac);
    map.setShortcutSet (ShortcutSet::ableton);
    // Deselect cedió Cmd+D: vive en Ctrl+Shift+A, y sus acordes ya no contienen Cmd+D
    CHECK (map.find ({ 'D', ctrl }, Context::playlist, false) != "playlist.deselect");
    const auto& desel = map.chordsFor ("playlist.deselect");
    CHECK (std::find (desel.begin(), desel.end(), Chord { 'D', ctrl }) == desel.end());
    CHECK (map.find ({ 'A', (std::uint8_t) (ctrl | shift) }, Context::playlist, false) == "playlist.deselect");
    // nada global roba la tecla antes que el panel enfocado
    CHECK (map.find ({ 'D', ctrl }, Context::global, false).empty());
}

TEST (cmdv4_livekeys_does_not_steal_cmd_d_outside_clip_launch)
{
    using namespace lynx::keys;
    const Chord cmdD { 'D', ctrl };
    // en los layouts del Modo Lineal (pattern / simple) la capa Live no toma Cmd+D: manda el KeyMap
    CHECK (lynx::livekeys::commandFor (cmdD, lynx::layoutstyle::Style::pattern) == lynx::livekeys::Command::none);
    CHECK (lynx::livekeys::commandFor (cmdD, lynx::layoutstyle::Style::simple) == lynx::livekeys::Command::none);
    // y en Clip-launch sigue siendo el Duplicate de Live (su casa original, round 190vm)
    CHECK (lynx::livekeys::commandFor (cmdD, lynx::layoutstyle::Style::clipLaunch) == lynx::livekeys::Command::duplicate);
}

TEST (cmdv4_repeat_time_duplicates_the_selected_clip_to_the_right)
{
    // la ruta con loop de PlaylistComponent::duplicateSelection: fuentes = la selección dentro del loop
    using namespace lynx;
    Song s;
    Clip c;
    c.pattern = 1;
    c.track = 0;
    c.start = 0;
    c.length = 4 * lynx::ppq; // un compás de 4/4
    s.playlist.push_back (c);

    const auto added = lynx::noteedit::repeatTime (s.playlist.edit(), 0, 4 * lynx::ppq, { 0 });
    CHECK (added.size() == 1);
    CHECK (s.playlist.size() == 2);
    CHECK (s.playlist[0].start == 0 && s.playlist[0].length == 4 * lynx::ppq); // el original, intacto
    CHECK (s.playlist[(std::size_t) added[0]].start == 4 * lynx::ppq);         // la copia, justo a la derecha
    CHECK (s.playlist[(std::size_t) added[0]].length == 4 * lynx::ppq);
    CHECK (s.playlist[(std::size_t) added[0]].pattern == 1);
}
