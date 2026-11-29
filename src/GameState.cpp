#include "GameState.h"

#include <cstdio>

bool GameState::allowed(AppState from, AppState to) {
    switch (from) {
        case AppState::Menu: return to == AppState::Transition;
        case AppState::Transition: return to == AppState::Playing;
        case AppState::Playing: return to == AppState::Paused || to == AppState::Finished;
        case AppState::Paused:
            return to == AppState::Playing      // Continuar / Esc
                || to == AppState::Transition   // Recomecar trilho (faz de novo a transicao)
                || to == AppState::Menu;        // Menu inicial
        case AppState::Finished:
            return to == AppState::Transition   // Recomecar
                || to == AppState::Menu;        // Menu inicial
    }
    return false;
}

bool GameState::go(AppState to) {
    if (!allowed(state_, to)) return false;
    std::printf("Estado: %s -> %s\n", name(state_), name(to));
    state_ = to;
    time_ = 0.0f;
    return true;
}

const char* GameState::name(AppState s) {
    switch (s) {
        case AppState::Menu: return "menu";
        case AppState::Transition: return "transicao";
        case AppState::Playing: return "jogo";
        case AppState::Paused: return "pausa";
        case AppState::Finished: return "fim";
    }
    return "?";
}
