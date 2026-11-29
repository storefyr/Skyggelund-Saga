// ============================================================================
//  Skyggelund Saga — "synergi-node" (proof-of-concept)
//
//  Viser rolle-synergi mellem de to centrale identiteter:
//    - Mørk Magi  (host)  kan TÆNDE noden  (Locked -> Lit,   "skygge-lys")
//    - Natur-ranger (join) kan GRO noden    (Lit    -> Grown, "frø i lyset")
//  Regeln: en handling fra én rolle muliggør en handling for den anden.
//
//  Rendering: Fastgrundr-stilen — SDL_Surface + SDL_UpdateWindowSurface
//  (wl_shm på Wayland), ingen GPU. Synk: TCP, newline-beskeder.
//  Én enhed: kør to instanser over 127.0.0.1 (host + join).
//  To Jolla'er: host på LAN-adresse, join fra den anden telefon.
//
//  Brug:
//    synergi_node --selftest                 (regel + transport, ingen vindue)
//    synergi_node --host [bind] [port]       (rolle = Mørk Magi, default 127.0.0.1:47110)
//    synergi_node --join <addr> <port>       (rolle = Natur-ranger)
//  Input i vinduet: tryk/swipe hvor som helst (eller tast MELLMRUM) = din rolle handler.
// ============================================================================

#include <SDL.h>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

constexpr int kWindowWidth = 540;
constexpr int kWindowHeight = 960;
constexpr int kTargetFps = 60;
constexpr int kDefaultPort = 47110;

// Nodens tilstand — dette er den delte virkelighed, som synkroniseres
enum class NodeState { Locked, Lit, Grown };
enum class Role { Magi, Ranger };

const char* stateName(NodeState s) {
    switch (s) {
        case NodeState::Locked: return "locked";
        case NodeState::Lit: return "lit";
        case NodeState::Grown: return "grown";
    }
    return "?";
}
NodeState parseState(const char* s) {
    if (std::strcmp(s, "lit") == 0) return NodeState::Lit;
    if (std::strcmp(s, "grown") == 0) return NodeState::Grown;
    return NodeState::Locked;
}
const char* roleName(Role r) { return r == Role::Magi ? "magi" : "ranger"; }

void log(const char* level, const std::string& msg) {
    std::fprintf(stderr, "[synergi][%s] %s\n", level, msg.c_str());
    std::fflush(stderr);
}

struct ActionResult {
    NodeState next;
    bool allowed;
    const char* note;
};

// ============================================================================
//  Synergi-reglen (pure function — derfor testbar uden UI):
//  Magi muliggør, Ranger udfører.
// ============================================================================
ActionResult applyAction(Role role, NodeState cur) {
    if (role == Role::Magi && cur == NodeState::Locked)
        return {NodeState::Lit, true, "Mørk Magi tænder noden med skygge-lys (locked->lit)"};
    if (role == Role::Ranger && cur == NodeState::Lit)
        return {NodeState::Grown, true, "Natur-ranger sår frø i det tændte lys (lit->grown)"};
    if (role == Role::Ranger && cur == NodeState::Locked)
        return {cur, false, "Natur-ranger afventer: noden skal tændes af Mørk Magi først"};
    return {cur, false, "handlingen ændrer ikke noden lige nu"};
}

// ============================================================================
//  Transport: newline-beskeder "STATE <locked|lit|grown> <rolle>\n"
// ============================================================================
bool sendState(int sock, NodeState s, Role by) {
    char msg[64];
    std::snprintf(msg, sizeof(msg), "STATE %s %s\n", stateName(s), roleName(by));
    return send(sock, msg, std::strlen(msg), 0) >= 0;
}

// Læs én besked (non-blocking). Parser bufferen først, så flere beskeder i
// samme recv-pakke heller ikke går tabt. Returnerer true hvis state ændret.
bool pollRemoteState(int sock, std::string& inbuf, NodeState& state) {
    if (sock < 0) return false;
    auto tryParse = [&]() -> bool {
        const size_t nl = inbuf.find('\n');
        if (nl == std::string::npos) return false;
        const std::string line = inbuf.substr(0, nl);
        inbuf.erase(0, nl + 1);
        char cmd[16] = {0}, st[16] = {0}, by[16] = {0};
        if (std::sscanf(line.c_str(), "%15s %15s %15s", cmd, st, by) == 3 &&
            std::strcmp(cmd, "STATE") == 0) {
            state = parseState(st);
            log("INFO", std::string("modtaget fra fjernspiller: STATE ") + st + " (" + by + ")");
            return true;
        }
        return false;
    };
    if (tryParse()) return true;
    fd_set rfds;
    FD_ZERO(&rfds);
    FD_SET(sock, &rfds);
    timeval tv{0, 0};
    if (select(sock + 1, &rfds, nullptr, nullptr, &tv) <= 0) return false;
    char tmp[256];
    const ssize_t n = recv(sock, tmp, sizeof(tmp), 0);
    if (n <= 0) return false;
    inbuf.append(tmp, static_cast<size_t>(n));
    return tryParse();
}

int makeListener(const char* bindAddr, int port, int& outPort) {
    const int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) return -1;
    int one = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    if (inet_pton(AF_INET, bindAddr, &addr.sin_addr) != 1) addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) { close(srv); return -1; }
    if (listen(srv, 1) != 0) { close(srv); return -1; }
    // non-blocking accept i spil-loopet
    fcntl(srv, F_SETFL, fcntl(srv, F_GETFL, 0) | O_NONBLOCK);
    socklen_t len = sizeof(addr);
    getsockname(srv, reinterpret_cast<sockaddr*>(&addr), &len);
    outPort = ntohs(addr.sin_port);
    return srv;
}

int connectPeer(const char* addrStr, int port) {
    const int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return -1;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    if (inet_pton(AF_INET, addrStr, &addr.sin_addr) != 1) { close(s); return -1; }
    if (connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) { close(s); return -1; }
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
    return s;
}

// ============================================================================
//  Selftest: regel + transport over loopback, uden vindue
// ============================================================================
int selfTest() {
    // 1) Synergi-reglen
    const ActionResult r1 = applyAction(Role::Ranger, NodeState::Locked);
    const ActionResult r2 = applyAction(Role::Magi, NodeState::Locked);
    const ActionResult r3 = applyAction(Role::Ranger, NodeState::Lit);
    const ActionResult r4 = applyAction(Role::Magi, NodeState::Grown);
    if (r1.allowed || r1.next != NodeState::Locked) { log("FEJL", "ranger må ikke gro på locked"); return 1; }
    if (!r2.allowed || r2.next != NodeState::Lit) { log("FEJL", "magi skal kunne tænde"); return 1; }
    if (!r3.allowed || r3.next != NodeState::Grown) { log("FEJL", "ranger skal kunne gro på lit"); return 1; }
    if (r4.allowed) { log("FEJL", "ingen må ændre grown"); return 1; }
    log("INFO", "regel OK: ranger-afvist-paa-locked, magi-taender, ranger-groer-paa-lit, grown-lukket");

    // 2) Transport over loopback: child joiner, parent host
    int port = 0;
    const int srv = makeListener("127.0.0.1", 0, port);
    if (srv < 0) { log("FEJL", std::string("listen: ") + std::strerror(errno)); return 1; }
    const pid_t pid = fork();
    if (pid == 0) {
        const int c = connectPeer("127.0.0.1", port);
        if (c < 0) _exit(2);
        sendState(c, NodeState::Lit, Role::Magi);
        sendState(c, NodeState::Grown, Role::Ranger);
        close(c);
        _exit(0);
    }
    int acc = -1;
    for (int i = 0; i < 200 && acc < 0; ++i) {  // non-blocking listener: retry indtil child forbinder
        acc = accept(srv, nullptr, nullptr);
        if (acc < 0) usleep(10000);
    }
    if (acc < 0) { log("FEJL", "accept fejlede (timeout)"); return 1; }
    std::string buf;
    NodeState got = NodeState::Locked;
    int states = 0;
    for (int i = 0; i < 100 && states < 2; ++i) {
        if (pollRemoteState(acc, buf, got)) ++states;
        else usleep(10000);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    close(acc);
    close(srv);
    if (states < 2 || got != NodeState::Grown) {
        log("FEJL", "transport: forventede 2 states, fik " + std::to_string(states));
        return 1;
    }
    log("INFO", "[synergi-selftest] OK regler=4/4 transport=loopback states=2 sidste=grown");
    return 0;
}

// ============================================================================
//  GUI: software-renderet vindue med noden i midten
// ============================================================================
int runGui(Role role, int listener, int peer) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        log("FATAL", std::string("SDL_Init: ") + SDL_GetError());
        return 1;
    }
    SDL_Window* window = SDL_CreateWindow(
        role == Role::Magi ? "Skyggelund — synergi-node (Mørk Magi)"
                           : "Skyggelund — synergi-node (Natur-ranger)",
        SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, kWindowWidth, kWindowHeight,
        SDL_WINDOW_SHOWN);
    if (window == nullptr) {
        log("FATAL", std::string("SDL_CreateWindow: ") + SDL_GetError());
        return 1;
    }
    SDL_Surface* surface = SDL_GetWindowSurface(window);
    if (surface == nullptr) {
        log("FATAL", std::string("SDL_GetWindowSurface: ") + SDL_GetError());
        return 1;
    }

    NodeState state = NodeState::Locked;
    std::string inbuf;
    log("INFO", std::string("rolle=") + roleName(role) +
                    " — tryk på skærmen (eller MELLMRUM) for at handle; noden starter locked");

    const std::uint64_t perfFreq = SDL_GetPerformanceFrequency();
    const std::uint64_t frameTicks = perfFreq / kTargetFps;
    bool running = true;
    while (running) {
        const std::uint64_t frameStart = SDL_GetPerformanceCounter();

        // accepter fjernspiller (host) / læs fjern-tilstand
        if (listener >= 0 && peer < 0) {
            const int acc = accept(listener, nullptr, nullptr);
            if (acc >= 0) {
                fcntl(acc, F_SETFL, fcntl(acc, F_GETFL, 0) | O_NONBLOCK);
                peer = acc;
                log("INFO", "fjernspiller tilsluttet");
                sendState(peer, state, role);  // synkroniser nuværende tilstand
            }
        }
        pollRemoteState(peer, inbuf, state);

        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) {
                running = false;
            } else if (event.type == SDL_FINGERDOWN || event.type == SDL_MOUSEBUTTONDOWN ||
                       (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_SPACE)) {
                const ActionResult r = applyAction(role, state);
                if (r.allowed) {
                    state = r.next;
                    log("INFO", std::string("lokal handling: ") + r.note);
                    sendState(peer, state, role);
                } else {
                    log("INFO", std::string("afvist: ") + r.note);
                }
            } else if (event.type == SDL_WINDOWEVENT &&
                       event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                surface = SDL_GetWindowSurface(window);
            }
        }

        // Tegn (software-sti): jordbrun baggrund, rolle-farve øverst, node i midten
        SDL_FillRect(surface, nullptr, SDL_MapRGB(surface->format, 50, 32, 22));
        const SDL_Rect roleStrip{0, 0, surface->w, 56};
        const Uint32 roleColor = role == Role::Magi ? SDL_MapRGB(surface->format, 96, 64, 150)
                                                    : SDL_MapRGB(surface->format, 70, 140, 80);
        SDL_FillRect(surface, &roleStrip, roleColor);
        const int nodeSize = 200;
        const SDL_Rect node{surface->w / 2 - nodeSize / 2, surface->h / 2 - nodeSize / 2, nodeSize,
                            nodeSize};
        Uint32 nodeColor;
        switch (state) {
            case NodeState::Locked: nodeColor = SDL_MapRGB(surface->format, 44, 48, 64); break;
            case NodeState::Lit: nodeColor = SDL_MapRGB(surface->format, 170, 210, 255); break;
            case NodeState::Grown: nodeColor = SDL_MapRGB(surface->format, 140, 220, 140); break;
        }
        SDL_FillRect(surface, &node, nodeColor);
        if (state == NodeState::Grown) {
            const SDL_Rect sprout{surface->w / 2 - 16, surface->h / 2 - nodeSize / 2 - 48, 32, 48};
            SDL_FillRect(surface, &sprout, SDL_MapRGB(surface->format, 90, 190, 90));
        }
        SDL_UpdateWindowSurface(window);

        const std::uint64_t elapsed = SDL_GetPerformanceCounter() - frameStart;
        if (elapsed < frameTicks) {
            const auto ms = static_cast<Uint32>((frameTicks - elapsed) * 1000 / perfFreq);
            if (ms > 0) SDL_Delay(ms);
        }
    }
    if (peer >= 0) close(peer);
    if (listener >= 0) close(listener);
    SDL_DestroyWindow(window);
    SDL_Quit();
    log("INFO", "afsluttet stabilt");
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc >= 2 && std::strcmp(argv[1], "--selftest") == 0) return selfTest();

    if (argc >= 2 && std::strcmp(argv[1], "--join") == 0) {
        if (argc < 4) {
            log("FATAL", "brug: synergi_node --join <addr> <port>");
            return 1;
        }
        const int peer = connectPeer(argv[2], std::atoi(argv[3]));
        if (peer < 0) {
            log("FATAL", std::string("kunne ikke forbinde til ") + argv[2] + ":" + argv[3]);
            return 1;
        }
        return runGui(Role::Ranger, -1, peer);
    }

    // default og --host: host = Mørk Magi
    const char* bindAddr = "127.0.0.1";
    int port = kDefaultPort;
    if (argc >= 2 && std::strcmp(argv[1], "--host") == 0) {
        if (argc >= 3) bindAddr = argv[2];
        if (argc >= 4) port = std::atoi(argv[3]);
    }
    int actualPort = 0;
    const int listener = makeListener(bindAddr, port, actualPort);
    if (listener < 0) {
        log("FATAL", std::string("kunne ikke lytte på ") + bindAddr + ":" + std::to_string(port));
        return 1;
    }
    log("INFO", std::string("lytter som Mørk Magi på ") + bindAddr + ":" + std::to_string(actualPort) +
                    " — join fra den anden Jolla med: synergi_node --join <denne-ip> " +
                    std::to_string(actualPort));
    return runGui(Role::Magi, listener, -1);
}
