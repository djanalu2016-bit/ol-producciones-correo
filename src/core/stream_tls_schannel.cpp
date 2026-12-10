// TLS con Schannel (Windows). Sin dependencias externas y usando los
// certificados del almacen de Windows.
#ifdef _WIN32

#ifndef SECURITY_WIN32
#define SECURITY_WIN32
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <security.h>
#include <schannel.h>
#include <sspi.h>
#include <wincrypt.h>

#include <cstring>
#include <vector>

#include "stream.h"
#include "util.h"

#pragma comment(lib, "secur32.lib")
#pragma comment(lib, "crypt32.lib")

namespace correo {

namespace {

std::string sspiErrorText(SECURITY_STATUS ss) {
  char buf[96];
  snprintf(buf, sizeof buf, "0x%08lX", (unsigned long)ss);
  switch (ss) {
    case SEC_E_UNTRUSTED_ROOT: return "el certificado del servidor no es de confianza";
    case SEC_E_WRONG_PRINCIPAL: return "el certificado del servidor no coincide con el nombre";
    case SEC_E_CERT_EXPIRED: return "el certificado del servidor esta vencido";
    case SEC_E_ILLEGAL_MESSAGE: return "el servidor no respondio como se esperaba (TLS " + std::string(buf) + ")";
    case SEC_E_ALGORITHM_MISMATCH: return "el servidor no acepta cifrado compatible (" + std::string(buf) + ")";
    default: return std::string("error TLS ") + buf;
  }
}

bool validateServerCert(PCCERT_CONTEXT cert, const std::wstring& hostW, std::string& err) {
  if (!cert) { err = "El servidor no presento certificado."; return false; }
  CERT_CHAIN_PARA para;
  memset(&para, 0, sizeof para);
  para.cbSize = sizeof para;
  PCCERT_CHAIN_CONTEXT chain = nullptr;
  if (!CertGetCertificateChain(nullptr, cert, nullptr, cert->hCertStore, &para, 0, nullptr, &chain)) {
    err = "No se pudo revisar el certificado del servidor.";
    return false;
  }
  SSL_EXTRA_CERT_CHAIN_POLICY_PARA extra;
  memset(&extra, 0, sizeof extra);
  extra.cbSize = sizeof extra;
  extra.dwAuthType = AUTHTYPE_SERVER;
  extra.pwszServerName = const_cast<wchar_t*>(hostW.c_str());
  CERT_CHAIN_POLICY_PARA policy;
  memset(&policy, 0, sizeof policy);
  policy.cbSize = sizeof policy;
  policy.pvExtraPolicyPara = &extra;
  CERT_CHAIN_POLICY_STATUS status;
  memset(&status, 0, sizeof status);
  status.cbSize = sizeof status;
  BOOL ok = CertVerifyCertificateChainPolicy(CERT_CHAIN_POLICY_SSL, chain, &policy, &status);
  CertFreeCertificateChain(chain);
  if (!ok || status.dwError != 0) {
    err = "El certificado del servidor no es valido.";
    return false;
  }
  return true;
}

class SchannelStream : public Stream {
 public:
  SchannelStream(Socket&& sock, CredHandle cred, CtxtHandle ctx, SecPkgContext_StreamSizes sizes,
                 const std::string& leftover)
      : sock_(std::move(sock)), cred_(cred), ctx_(ctx), sizes_(sizes) {
    inBuf_.resize(sizes_.cbHeader + sizes_.cbMaximumMessage + sizes_.cbTrailer);
    if (!leftover.empty() && leftover.size() <= inBuf_.size()) {
      memcpy(inBuf_.data(), leftover.data(), leftover.size());
      dataLen_ = leftover.size();
    }
  }

  ~SchannelStream() override { close(); }

  int read(char* buf, int len) override {
    if (!pending_.empty()) return drain(buf, len);
    while (true) {
      int n = sock_.readSome(inBuf_.data() + dataLen_, (int)(inBuf_.size() - dataLen_));
      if (n <= 0) { err_ = "Se corto la conexion con el servidor."; return -1; }
      dataLen_ += (size_t)n;
      SECURITY_STATUS ss = decrypt();
      if (ss == SEC_E_OK) {
        if (pending_.empty()) continue;
        return drain(buf, len);
      }
      if (ss == SEC_E_INCOMPLETE_MESSAGE) {
        if (dataLen_ >= inBuf_.size()) { err_ = "Respuesta TLS demasiado grande."; return -1; }
        continue;
      }
      if (ss == SEC_I_CONTEXT_EXPIRED) return 0;
      if (ss == SEC_I_RENEGOTIATE) { err_ = "El servidor pidio renegociar el cifrado."; return -1; }
      err_ = "Error al descifrar la respuesta del servidor.";
      return -1;
    }
  }

  bool write(const char* buf, size_t len) override {
    size_t sent = 0;
    while (sent < len) {
      size_t chunk = len - sent;
      if (chunk > sizes_.cbMaximumMessage) chunk = sizes_.cbMaximumMessage;
      std::vector<char> out(sizes_.cbHeader + chunk + sizes_.cbTrailer);
      SecBuffer buffers[4];
      buffers[0].BufferType = SECBUFFER_STREAM_HEADER;
      buffers[0].pvBuffer = out.data();
      buffers[0].cbBuffer = sizes_.cbHeader;
      buffers[1].BufferType = SECBUFFER_DATA;
      buffers[1].pvBuffer = out.data() + sizes_.cbHeader;
      buffers[1].cbBuffer = (unsigned long)chunk;
      memcpy(buffers[1].pvBuffer, buf + sent, chunk);
      buffers[2].BufferType = SECBUFFER_STREAM_TRAILER;
      buffers[2].pvBuffer = out.data() + sizes_.cbHeader + chunk;
      buffers[2].cbBuffer = sizes_.cbTrailer;
      buffers[3].BufferType = SECBUFFER_EMPTY;
      buffers[3].pvBuffer = nullptr;
      buffers[3].cbBuffer = 0;
      SecBufferDesc desc = {SECBUFFER_VERSION, 4, buffers};
      SECURITY_STATUS ss = EncryptMessage(&ctx_, 0, &desc, 0);
      if (ss != SEC_E_OK) { err_ = "No se pudo cifrar el envio: " + sspiErrorText(ss); return false; }
      size_t total = buffers[0].cbBuffer + buffers[1].cbBuffer + buffers[2].cbBuffer;
      std::string err;
      if (!sock_.writeAll(out.data(), total, err)) { err_ = err; return false; }
      sent += chunk;
    }
    return true;
  }

  void close() override {
    if (haveCtx_) {
      DWORD type = SCHANNEL_SHUTDOWN;
      SecBuffer out = {SECBUFFER_TOKEN, sizeof type, &type};
      SecBufferDesc desc = {SECBUFFER_VERSION, 1, &out};
      ApplyControlToken(&ctx_, &desc);
      DWORD flags = 0;
      TimeStamp ts;
      SecBuffer empty = {SECBUFFER_EMPTY, 0, nullptr};
      SecBufferDesc outDesc = {SECBUFFER_VERSION, 1, &empty};
      InitializeSecurityContext(&cred_, &ctx_, nullptr, ISC_REQ_STREAM, 0, 0, nullptr, 0, nullptr,
                                &outDesc, &flags, &ts);
      DeleteSecurityContext(&ctx_);
      haveCtx_ = false;
    }
    if (haveCred_) {
      FreeCredentialsHandle(&cred_);
      haveCred_ = false;
    }
    sock_.close();
  }

  const std::string& error() const override { return err_; }
  bool ok() const override { return !err_.empty() ? false : sock_.valid(); }

 private:
  int drain(char* buf, int len) {
    size_t n = std::min((size_t)len, pending_.size());
    memcpy(buf, pending_.data(), n);
    pending_.erase(pending_.begin(), pending_.begin() + n);
    return (int)n;
  }

  SECURITY_STATUS decrypt() {
    SecBuffer buffers[4];
    buffers[0].BufferType = SECBUFFER_DATA;
    buffers[0].pvBuffer = inBuf_.data();
    buffers[0].cbBuffer = (unsigned long)dataLen_;
    buffers[1].BufferType = SECBUFFER_EMPTY;
    buffers[2].BufferType = SECBUFFER_EMPTY;
    buffers[3].BufferType = SECBUFFER_EMPTY;
    SecBufferDesc desc = {SECBUFFER_VERSION, 4, buffers};
    SECURITY_STATUS ss = DecryptMessage(&ctx_, &desc, 0, nullptr);
    if (ss == SEC_E_OK || ss == SEC_I_RENEGOTIATE || ss == SEC_I_CONTEXT_EXPIRED) {
      // Extrae el texto claro y guarda lo que sobre.
      for (int i = 0; i < 4; i++) {
        if (buffers[i].BufferType == SECBUFFER_DATA && buffers[i].cbBuffer > 0) {
          pending_.insert(pending_.end(), (char*)buffers[i].pvBuffer,
                          (char*)buffers[i].pvBuffer + buffers[i].cbBuffer);
        }
      }
      for (int i = 0; i < 4; i++) {
        if (buffers[i].BufferType == SECBUFFER_EXTRA && buffers[i].cbBuffer > 0) {
          memmove(inBuf_.data(), inBuf_.data() + (dataLen_ - buffers[i].cbBuffer), buffers[i].cbBuffer);
          dataLen_ = buffers[i].cbBuffer;
          return ss;
        }
      }
      dataLen_ = 0;
    }
    return ss;
  }

  Socket sock_;
  CredHandle cred_;
  CtxtHandle ctx_;
  SecPkgContext_StreamSizes sizes_;
  std::vector<char> inBuf_;
  size_t dataLen_ = 0;
  std::string pending_;
  std::string err_;
  bool haveCtx_ = true;
  bool haveCred_ = true;
};

}  // namespace

bool tlsAvailable() { return true; }

std::unique_ptr<Stream> makeTlsStream(Socket&& sock, const std::string& host, int timeoutMs,
                                      std::string& err) {
  (void)timeoutMs;
  SCHANNEL_CRED sc;
  memset(&sc, 0, sizeof sc);
  sc.dwVersion = SCHANNEL_CRED_VERSION;
  sc.grbitEnabledProtocols = SP_PROT_TLS1_2_CLIENT;
  sc.dwFlags = SCH_CRED_MANUAL_CRED_VALIDATION | SCH_CRED_NO_DEFAULT_CREDS;
  CredHandle cred;
  TimeStamp expiry;
  SECURITY_STATUS ss = AcquireCredentialsHandle(nullptr, const_cast<SEC_WCHAR*>(UNISP_NAME),
                                                SECPKG_CRED_OUTBOUND, nullptr, &sc, nullptr, nullptr,
                                                &cred, &expiry);
  if (ss != SEC_E_OK) {
    err = "No se pudo iniciar el cifrado TLS: " + sspiErrorText(ss);
    return nullptr;
  }
  std::wstring hostW = utf8ToWide(host);
  DWORD flags = ISC_REQ_SEQUENCE_DETECT | ISC_REQ_REPLAY_DETECT | ISC_REQ_CONFIDENTIALITY |
                ISC_REQ_EXTENDED_ERROR | ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM |
                ISC_REQ_MANUAL_CRED_VALIDATION;
  CtxtHandle ctx;
  bool haveCtx = false;
  SecBuffer outBuf = {SECBUFFER_TOKEN, 0, nullptr};
  SecBufferDesc outDesc = {SECBUFFER_VERSION, 1, &outBuf};
  DWORD outFlags = 0;
  ss = InitializeSecurityContext(&cred, nullptr, const_cast<wchar_t*>(hostW.c_str()), flags, 0, 0,
                                 nullptr, 0, &ctx, &outDesc, &outFlags, &expiry);
  // El primer paso ya creo el contexto del saludo: hay que usarlo en los siguientes.
  if (ss == SEC_I_CONTINUE_NEEDED || ss == SEC_E_OK || ss == SEC_E_INCOMPLETE_MESSAGE) haveCtx = true;
  // Nota: el bloque siguiente completa el handshake.
  std::vector<char> inData;
  std::string leftover;
  int step = 0;
  while (true) {
    if (ss == SEC_I_CONTINUE_NEEDED || ss == SEC_E_OK) {
      if (outDesc.cBuffers > 0 && outBuf.cbBuffer > 0) {
        std::string werr;
        bool ok = sock.writeAll((const char*)outBuf.pvBuffer, outBuf.cbBuffer, werr);
        if (outBuf.pvBuffer) FreeContextBuffer(outBuf.pvBuffer);
        if (!ok) { err = werr; break; }
      }
      if (ss == SEC_E_OK) break;
      // lee mas datos del servidor
      char tmp[16384];
      int n = sock.readSome(tmp, sizeof tmp);
      if (n <= 0) { err = "El servidor cerro la conexion durante el saludo TLS."; break; }
      inData.insert(inData.end(), tmp, tmp + n);
    } else if (ss == SEC_E_INCOMPLETE_MESSAGE) {
      char tmp[16384];
      int n = sock.readSome(tmp, sizeof tmp);
      if (n <= 0) { err = "El servidor cerro la conexion durante el saludo TLS."; break; }
      inData.insert(inData.end(), tmp, tmp + n);
    } else {
      err = "No se pudo establecer la conexion segura: " + sspiErrorText(ss);
      break;
    }

    SecBuffer inBuffers[2];
    inBuffers[0].BufferType = SECBUFFER_TOKEN;
    inBuffers[0].pvBuffer = inData.empty() ? nullptr : inData.data();
    inBuffers[0].cbBuffer = (unsigned long)inData.size();
    inBuffers[1].BufferType = SECBUFFER_EMPTY;
    inBuffers[1].pvBuffer = nullptr;
    inBuffers[1].cbBuffer = 0;
    SecBufferDesc inDesc = {SECBUFFER_VERSION, 2, inBuffers};
    outBuf = SecBuffer{SECBUFFER_TOKEN, 0, nullptr};
    outDesc = SecBufferDesc{SECBUFFER_VERSION, 1, &outBuf};
    outFlags = 0;
    ss = InitializeSecurityContext(&cred, haveCtx ? &ctx : nullptr,
                                   const_cast<wchar_t*>(hostW.c_str()), flags, 0, 0, &inDesc, 0,
                                   haveCtx ? nullptr : &ctx, &outDesc, &outFlags, &expiry);
    if (ss != SEC_E_OK && ss != SEC_I_CONTINUE_NEEDED && ss != SEC_E_INCOMPLETE_MESSAGE) {
      char hex[96];
      int hn = 0;
      for (size_t i = 0; i < inData.size() && i < 10 && hn < 80; i++)
        hn += snprintf(hex + hn, sizeof hex - hn, "%02X ", (unsigned char)inData[i]);
      char det[240];
      snprintf(det, sizeof det, "paso %d del saludo TLS, %u bytes recibidos [%s]: %s", step,
               (unsigned)inData.size(), hex, sspiErrorText(ss).c_str());
      err = det;
      break;
    }
    step++;
    if (!haveCtx && (ss == SEC_E_OK || ss == SEC_I_CONTINUE_NEEDED || ss == SEC_I_INCOMPLETE_CREDENTIALS)) {
      haveCtx = true;
    }
    if (ss == SEC_E_OK && inBuffers[1].BufferType == SECBUFFER_EXTRA && inBuffers[1].cbBuffer > 0) {
      size_t extra = inBuffers[1].cbBuffer;
      leftover.assign(inData.end() - (long)extra, inData.end());
    }
    // guarda el resto que haya sobrado del mensaje
    if (inBuffers[1].BufferType == SECBUFFER_EXTRA && inBuffers[1].cbBuffer > 0) {
      size_t extra = inBuffers[1].cbBuffer;
      memmove(inData.data(), inData.data() + (inData.size() - extra), extra);
      inData.resize(extra);
    } else if (ss != SEC_E_INCOMPLETE_MESSAGE) {
      inData.clear();
    }
  }

  if (ss != SEC_E_OK) {
    if (haveCtx) DeleteSecurityContext(&ctx);
    FreeCredentialsHandle(&cred);
    if (err.empty()) err = "No se pudo establecer la conexion segura.";
    return nullptr;
  }

  PCCERT_CONTEXT remoteCert = nullptr;
  if (QueryContextAttributes(&ctx, SECPKG_ATTR_REMOTE_CERT_CONTEXT, &remoteCert) == SEC_E_OK) {
    bool okCert = validateServerCert(remoteCert, hostW, err);
    CertFreeCertificateContext(remoteCert);
    if (!okCert) {
      DeleteSecurityContext(&ctx);
      FreeCredentialsHandle(&cred);
      return nullptr;
    }
  } else {
    err = "El servidor no presento certificado.";
    DeleteSecurityContext(&ctx);
    FreeCredentialsHandle(&cred);
    return nullptr;
  }

  SecPkgContext_StreamSizes sizes;
  if (QueryContextAttributes(&ctx, SECPKG_ATTR_STREAM_SIZES, &sizes) != SEC_E_OK) {
    err = "No se pudo preparar el cifrado.";
    DeleteSecurityContext(&ctx);
    FreeCredentialsHandle(&cred);
    return nullptr;
  }
  return std::unique_ptr<Stream>(new SchannelStream(std::move(sock), cred, ctx, sizes, leftover));
}

}  // namespace correo

#endif  // _WIN32
