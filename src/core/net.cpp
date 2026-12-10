#include <cstdlib>
#include "net.h"

#include <cstring>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace correo {

#ifdef _WIN32
static const intptr_t kInvalid = (intptr_t)INVALID_SOCKET;
#else
static const intptr_t kInvalid = -1;
#endif

Socket::Socket() : h_(kInvalid) {}
Socket::~Socket() { close(); }

Socket::Socket(Socket&& other) noexcept : h_(other.h_) { other.h_ = kInvalid; }
Socket& Socket::operator=(Socket&& other) noexcept {
  if (this != &other) {
    close();
    h_ = other.h_;
    other.h_ = kInvalid;
  }
  return *this;
}

bool Socket::globalInit(std::string& err) {
#ifdef _WIN32
  static bool done = false;
  if (done) return true;
  WSADATA wsa;
  if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
    err = "No se pudo iniciar Winsock.";
    return false;
  }
  done = true;
#endif
  (void)err;
  return true;
}

std::string Socket::lastSocketError() {
#ifdef _WIN32
  int e = WSAGetLastError();
  char buf[256];
  snprintf(buf, sizeof buf, "error de red %d", e);
  return buf;
#else
  return std::string(strerror(errno));
#endif
}

bool Socket::connectTo(const std::string& host, int port, int timeoutMs, std::string& err) {
  close();
  struct addrinfo hints;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = AF_UNSPEC;
  hints.ai_socktype = SOCK_STREAM;
  char portStr[16];
  snprintf(portStr, sizeof portStr, "%d", port);
  struct addrinfo* res = nullptr;
  int rc = getaddrinfo(host.c_str(), portStr, &hints, &res);
  if (rc != 0 || !res) {
    err = "No se encontro el servidor " + host + ".";
    return false;
  }
  std::string lastErr = "No se pudo conectar con " + host + ".";
  for (struct addrinfo* ai = res; ai; ai = ai->ai_next) {
#ifdef _WIN32
    SOCKET s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
    if (s == INVALID_SOCKET) continue;
    u_long nonblock = 1;
    ioctlsocket(s, FIONBIO, &nonblock);
#else
    int s = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
    if (s < 0) continue;
    int flags = fcntl(s, F_GETFL, 0);
    fcntl(s, F_SETFL, flags | O_NONBLOCK);
#endif
    int cr = ::connect(s, ai->ai_addr, (int)ai->ai_addrlen);
    bool connected = false;
    if (cr == 0) {
      connected = true;
    } else {
      fd_set wfds, efds;
      FD_ZERO(&wfds);
      FD_ZERO(&efds);
      FD_SET(s, &wfds);
      FD_SET(s, &efds);
      struct timeval tv;
      tv.tv_sec = timeoutMs / 1000;
      tv.tv_usec = (timeoutMs % 1000) * 1000;
      int sr = select((int)s + 1, nullptr, &wfds, &efds, &tv);
      if (sr > 0 && FD_ISSET(s, &wfds) && !FD_ISSET(s, &efds)) {
        int soerr = 0;
        socklen_t sl = sizeof soerr;
        getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&soerr, &sl);
        connected = (soerr == 0);
      }
    }
    if (!connected) {
      lastErr = "No se pudo conectar con " + host + ":" + portStr + ". " + lastSocketError();
#ifdef _WIN32
      closesocket(s);
#else
      ::close(s);
#endif
      continue;
    }
    // vuelve a modo bloqueante con timeouts
#ifdef _WIN32
    nonblock = 0;
    ioctlsocket(s, FIONBIO, &nonblock);
    DWORD tv = (DWORD)timeoutMs;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&tv, sizeof tv);
    BOOL nodelay = TRUE;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&nodelay, sizeof nodelay);
#else
    fcntl(s, F_SETFL, flags);
    struct timeval stv;
    stv.tv_sec = timeoutMs / 1000;
    stv.tv_usec = (timeoutMs % 1000) * 1000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &stv, sizeof stv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &stv, sizeof stv);
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
#endif
    h_ = (intptr_t)s;
    break;
  }
  freeaddrinfo(res);
  if (!valid()) {
    err = lastErr;
    return false;
  }
  return true;
}

void Socket::setTimeouts(int recvMs, int sendMs) {
  if (!valid()) return;
#ifdef _WIN32
  DWORD a = (DWORD)recvMs, b = (DWORD)sendMs;
  setsockopt((SOCKET)h_, SOL_SOCKET, SO_RCVTIMEO, (const char*)&a, sizeof a);
  setsockopt((SOCKET)h_, SOL_SOCKET, SO_SNDTIMEO, (const char*)&b, sizeof b);
#else
  struct timeval a, b;
  a.tv_sec = recvMs / 1000; a.tv_usec = (recvMs % 1000) * 1000;
  b.tv_sec = sendMs / 1000; b.tv_usec = (sendMs % 1000) * 1000;
  setsockopt((int)h_, SOL_SOCKET, SO_RCVTIMEO, &a, sizeof a);
  setsockopt((int)h_, SOL_SOCKET, SO_SNDTIMEO, &b, sizeof b);
#endif
}

int Socket::readSome(char* buf, int len) {
  if (!valid()) return -1;
#ifdef _WIN32
  int n = recv((SOCKET)h_, buf, len, 0);
  if (n == SOCKET_ERROR) return -1;
  return n;
#else
  ssize_t n = recv((int)h_, buf, (size_t)len, 0);
  if (n < 0) return -1;
  return (int)n;
#endif
}

bool Socket::writeAll(const char* buf, size_t len, std::string& err) {
  if (!valid()) { err = "Conexion cerrada."; return false; }
  size_t sent = 0;
  while (sent < len) {
#ifdef _WIN32
    int n = send((SOCKET)h_, buf + sent, (int)(len - sent), 0);
    if (n == SOCKET_ERROR || n <= 0) { err = "Error al enviar datos. " + lastSocketError(); return false; }
#else
    ssize_t n = send((int)h_, buf + sent, len - sent, MSG_NOSIGNAL);
    if (n <= 0) { err = "Error al enviar datos. " + lastSocketError(); return false; }
#endif
    sent += (size_t)n;
  }
  return true;
}

void Socket::close() {
  if (!valid()) return;
#ifdef _WIN32
  closesocket((SOCKET)h_);
#else
  ::close((int)h_);
#endif
  h_ = kInvalid;
}

bool Socket::valid() const { return h_ != kInvalid; }

Socket Socket::fromHandle(intptr_t h) {
  Socket s;
  s.h_ = h;
  return s;
}

TcpListener::TcpListener() : h_(-1) {}
TcpListener::~TcpListener() { close(); }

void TcpListener::close() {
  if (h_ < 0) return;
#ifdef _WIN32
  closesocket((SOCKET)h_);
#else
  ::close((int)h_);
#endif
  h_ = -1;
}

bool TcpListener::listenOn(int port, int& outPort, std::string& err) {
  std::string e;
  if (!Socket::globalInit(e)) { err = e; return false; }
  close();
#ifdef _WIN32
  SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (s == INVALID_SOCKET) { err = "No se pudo crear el socket de prueba."; return false; }
  BOOL reuse = TRUE;
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&reuse, sizeof reuse);
#else
  int s = socket(AF_INET, SOCK_STREAM, 0);
  if (s < 0) { err = "No se pudo crear el socket de prueba."; return false; }
  int reuse = 1;
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse);
#endif
  struct sockaddr_in addr;
  memset(&addr, 0, sizeof addr);
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = htons((unsigned short)port);
  if (bind(s, (struct sockaddr*)&addr, sizeof addr) != 0) {
    err = "No se pudo abrir el puerto de prueba.";
#ifdef _WIN32
    closesocket(s);
#else
    ::close(s);
#endif
    return false;
  }
  if (listen(s, 4) != 0) {
    err = "No se pudo escuchar en el puerto de prueba.";
#ifdef _WIN32
    closesocket(s);
#else
    ::close(s);
#endif
    return false;
  }
  struct sockaddr_in bound;
  socklen_t bl = sizeof bound;
  getsockname(s, (struct sockaddr*)&bound, &bl);
  outPort = ntohs(bound.sin_port);
  h_ = (intptr_t)s;
  return true;
}

Socket TcpListener::acceptOne(int timeoutMs) {
  Socket result;
  if (h_ < 0) return result;
  fd_set rfds;
  FD_ZERO(&rfds);
  struct timeval tv;
  tv.tv_sec = timeoutMs / 1000;
  tv.tv_usec = (timeoutMs % 1000) * 1000;
#ifdef _WIN32
  SOCKET ls = (SOCKET)h_;
  FD_SET(ls, &rfds);
  int sr = select(0, &rfds, nullptr, nullptr, &tv);
#else
  int ls = (int)h_;
  FD_SET(ls, &rfds);
  int sr = select(ls + 1, &rfds, nullptr, nullptr, &tv);
#endif
  if (sr <= 0) return result;
#ifdef _WIN32
  SOCKET c = accept(ls, nullptr, nullptr);
  if (c == INVALID_SOCKET) return result;
  DWORD to = 5000;
  setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char*)&to, sizeof to);
  setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, (const char*)&to, sizeof to);
#else
  int c = accept(ls, nullptr, nullptr);
  if (c < 0) return result;
  struct timeval to;
  to.tv_sec = 5; to.tv_usec = 0;
  setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &to, sizeof to);
  setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &to, sizeof to);
#endif
  // usa el constructor de movimiento via colocacion simple
  Socket out;
  // Socket no expone el handle: se crea mediante un truco de asignacion
  out = Socket::fromHandle((intptr_t)c);
  return out;
}

}  // namespace correo
