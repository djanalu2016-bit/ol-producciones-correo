// Sockets TCP basicos, multiplataforma (Winsock / BSD).
#pragma once
#include <cstdint>
#include <string>

namespace correo {

class Socket {
 public:
  Socket();
  ~Socket();
  Socket(Socket&& other) noexcept;
  Socket& operator=(Socket&& other) noexcept;
  Socket(const Socket&) = delete;
  Socket& operator=(const Socket&) = delete;

  static bool globalInit(std::string& err);
  bool connectTo(const std::string& host, int port, int timeoutMs, std::string& err);
  // >0 bytes leidos, 0 conexion cerrada, -1 error/timeout
  int readSome(char* buf, int len);
  bool writeAll(const char* buf, size_t len, std::string& err);
  void close();
  bool valid() const;
  intptr_t handle() const { return h_; }
  static Socket fromHandle(intptr_t h);
  void setTimeouts(int recvMs, int sendMs);
  static std::string lastSocketError();

 private:
  intptr_t h_;
};

class TcpListener {
 public:
  TcpListener();
  ~TcpListener();
  bool listenOn(int port, int& outPort, std::string& err);
  Socket acceptOne(int timeoutMs);
  void close();
  bool valid() const { return h_ >= 0; }

 private:
  intptr_t h_;
};

}  // namespace correo
