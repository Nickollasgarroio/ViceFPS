// Textos da interface. Cada linha: pt, en, es, it, ru (ordem de Lang).
#include "vicefps.h"

static const wchar_t* const kText[T_COUNT][LANG_COUNT] = {
    {L"Overlay", L"Overlay", L"Overlay", L"Overlay", L"Оверлей"},
    {L"Modo", L"Mode", L"Modo", L"Modalità", L"Режим"},
    {L"Posição", L"Position", L"Posición", L"Posizione", L"Положение"},
    {L"Mover com o mouse", L"Move with the mouse", L"Mover con el ratón", L"Sposta con il mouse", L"Переместить мышью"},
    {L"Opacidade", L"Opacity", L"Opacidad", L"Opacità", L"Непрозрачность"},
    {L"Fundo", L"Background", L"Fondo", L"Sfondo", L"Фон"},
    {L"Tamanho", L"Size", L"Tamaño", L"Dimensione", L"Размер"},
    {L"Idioma", L"Language", L"Idioma", L"Lingua", L"Язык"},
    {L"Fechar", L"Close", L"Cerrar", L"Chiudi", L"Закрыть"},
    {L"Ligado", L"On", L"Activado", L"Attivo", L"Вкл."},
    {L"Desligado", L"Off", L"Desactivado", L"Disattivato", L"Выкл."},
    {L"Com fundo", L"On", L"Con fondo", L"Con sfondo", L"Есть"},
    {L"Sem fundo", L"Off", L"Sin fondo", L"Senza sfondo", L"Нет"},
    {L"Compacto", L"Compact", L"Compacto", L"Compatta", L"Компактный"},
    {L"Normal", L"Normal", L"Normal", L"Normale", L"Обычный"},
    {L"Detalhado", L"Detailed", L"Detallado", L"Dettagliata", L"Подробный"},
    {L"Completo", L"Full", L"Completo", L"Completa", L"Полный"},
    {L"Superior esquerdo", L"Top left", L"Superior izquierda", L"In alto a sinistra", L"Сверху слева"},
    {L"Superior centro", L"Top center", L"Superior centro", L"In alto al centro", L"Сверху по центру"},
    {L"Superior direito", L"Top right", L"Superior derecha", L"In alto a destra", L"Сверху справа"},
    {L"Inferior esquerdo", L"Bottom left", L"Inferior izquierda", L"In basso a sinistra", L"Снизу слева"},
    {L"Inferior centro", L"Bottom center", L"Inferior centro", L"In basso al centro", L"Снизу по центру"},
    {L"Inferior direito", L"Bottom right", L"Inferior derecha", L"In basso a destra", L"Снизу справа"},
    {L"Personalizada", L"Custom", L"Personalizada", L"Personalizzata", L"Своё"},
    {L"↑ ↓ escolhe     ← → muda     Esc fecha", L"↑ ↓ select     ← → change     Esc close", L"↑ ↓ elegir     ← → cambiar     Esc cerrar",
     L"↑ ↓ seleziona     ← → cambia     Esc chiudi", L"↑ ↓ выбор     ← → изменить     Esc закрыть"},
    {L"Com o mouse, clique nas opções", L"With the mouse, click the options", L"Con el ratón, haz clic en las opciones",
     L"Con il mouse, clicca sulle opzioni", L"Мышью: щёлкайте по пунктам"},
    {L"Arraste o overlay com o mouse", L"Drag the overlay with the mouse", L"Arrastra el overlay con el ratón",
     L"Trascina l'overlay con il mouse", L"Перетащите оверлей мышью"},
    {L"Setas: 1 px (Shift: 10 px)     Roda: tamanho     Enter: pronto", L"Arrows: 1 px (Shift: 10 px)     Wheel: size     Enter: done",
     L"Flechas: 1 px (Shift: 10 px)     Rueda: tamaño     Enter: listo", L"Frecce: 1 px (Shift: 10 px)     Rotella: dimensione     Invio: fatto",
     L"Стрелки: 1 px (Shift: 10 px)     Колесо: размер     Enter: готово"},
    {L"base", L"base", L"base", L"base", L"база"},
    {L"gerados", L"generated", L"generados", L"generati", L"генер."},
    {L"MÍN", L"MIN", L"MÍN", L"MIN", L"МИН"},
    {L"MÉD", L"AVG", L"MED", L"MED", L"СРЕД"},
    {L"MÁX", L"MAX", L"MÁX", L"MAX", L"МАКС"},
    {L"sem dados (NVML)", L"no data (NVML)", L"sin datos (NVML)", L"nessun dato (NVML)", L"нет данных (NVML)"},
    {L"n/d", L"n/a", L"n/d", L"n/d", L"н/д"},
    {L"jogo", L"game", L"juego", L"gioco", L"игра"},
    {L"sessão", L"session", L"sesión", L"sessione", L"сеанс"},
};
static const wchar_t* const kNames[LANG_COUNT] = {L"Português", L"English", L"Español", L"Italiano", L"Русский"};
static const wchar_t* const kCodes[LANG_COUNT] = {L"pt", L"en", L"es", L"it", L"ru"};

const wchar_t* Tr(Text t) { return kText[t][g_cfg.lang]; }
const wchar_t* LangName(int lang) { return kNames[lang]; }
const wchar_t* LangCode(int lang) { return kCodes[lang]; }

int LangFromCode(const wchar_t* code) {
    for (int i = 0; i < LANG_COUNT; ++i) if (_wcsnicmp(code, kCodes[i], 2) == 0) return i;
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {  // auto: idioma do Windows
        case LANG_PORTUGUESE: return LANG_PT;
        case LANG_SPANISH: return LANG_ES;
        case LANG_ITALIAN: return LANG_IT;
        case LANG_RUSSIAN: return LANG_RU;
        default: return LANG_EN;
    }
}
