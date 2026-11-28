/*
 * GameState - maquina de estados da aplicacao (Fase 6).
 *
 *            Iniciar trilho              fim (2.5 s)
 *   MENU  ------------------>  TRANSICAO  ----------->  JOGO  <--- Esc / Continuar ---+
 *    ^                            ^                       |                          |
 *    |                            |                       +---- Esc -----------> PAUSA
 *    |                            +------------------- Recomecar trilho -------------+
 *    +----------------------------------------------- Menu inicial ------------------+
 *                                                    (Sair: fecha a app)
 *
 * So as transicoes desta tabela sao aceites (go() devolve false nas outras):
 * assim, por exemplo, um Esc durante a transicao ou um Enter durante o jogo
 * nao fazem nada. Cada estado decide:
 *   - se a simulacao (Ride) anda: so no JOGO;
 *   - quem controla a camara: apresentacao (MENU), interpolacao (TRANSICAO),
 *     jogo (JOGO), vista de cima (PAUSA);
 *   - se o cursor esta preso (JOGO, TRANSICAO) ou livre (MENU, PAUSA);
 *   - que UI se desenha por cima.
 */
#pragma once

enum class AppState { Menu, Transition, Playing, Paused };

class GameState {
public:
    explicit GameState(AppState initial = AppState::Menu) : state_(initial) {}

    AppState state() const { return state_; }
    bool is(AppState s) const { return state_ == s; }
    float timeInState() const { return time_; }  // s desde a ultima mudanca
    void update(float dt) { time_ += dt; }

    // Tenta mudar de estado; so as transicoes da tabela sao aceites.
    bool go(AppState to);
    static bool allowed(AppState from, AppState to);
    static const char* name(AppState s);

    bool simulationRuns() const { return state_ == AppState::Playing; }
    bool cursorCaptured() const { return state_ == AppState::Playing || state_ == AppState::Transition; }

    // So para screenshots: fixa o tempo no estado (ex. meio da transicao).
    void setTimeInState(float t) { time_ = t; }

private:
    AppState state_;
    float time_ = 0.0f;
};
