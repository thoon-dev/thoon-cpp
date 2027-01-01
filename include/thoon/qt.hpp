#pragma once

// Optional Qt Network transport adapter for thoon::Client.
// Guarded so including this header without Qt enabled is a safe no-op.
// Enable by compiling with -DTHOON_WITH_QT (or linking Qt::Network which defines QT_NETWORK_LIB).
//
// Caveat: This adapter uses a nested QEventLoop to bridge Qt's asynchronous QNetworkReply
// into thoon::HttpTransport's synchronous interface. Avoid invoking it from re-entrant UI
// event handlers, modal dialogs, or application shutdown paths; prefer running Thoon calls
// on a worker thread or integrating QNetworkAccessManager directly for fully async UI code.

#if defined(THOON_WITH_QT) || defined(QT_NETWORK_LIB)

#include "thoon/thoon.hpp"

#include <QByteArray>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <memory>
#include <stdexcept>
#include <string>

namespace thoon::qt {

namespace detail {

struct ReplyDeleter {
  void operator()(QNetworkReply* reply) const noexcept {
    if (reply) reply->deleteLater();
  }
};

}  // namespace detail

inline HttpTransport make_transport(QNetworkAccessManager& manager,
                                    int default_transfer_timeout_ms = 10000) {
  return [&manager, default_transfer_timeout_ms](const HttpRequest& req) -> HttpResponse {
    QNetworkRequest qreq(QUrl(QString::fromStdString(req.url)));
    qreq.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                      QNetworkRequest::ManualRedirectPolicy);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    const int timeout_ms = req.timeout_seconds < 0
                               ? default_transfer_timeout_ms
                               : (req.timeout_seconds == 0 ? 0 : req.timeout_seconds * 1000);
    if (timeout_ms > 0) qreq.setTransferTimeout(timeout_ms);
#endif
    for (const auto& [k, v] : req.headers) {
      qreq.setRawHeader(QByteArray::fromStdString(k), QByteArray::fromStdString(v));
    }

    const qsizetype body_size = static_cast<qsizetype>(req.body.size());
    std::unique_ptr<QNetworkReply, detail::ReplyDeleter> reply;
    if (req.method == "POST") {
      QByteArray body(req.body.data(), body_size);
      reply.reset(manager.post(qreq, body));
    } else if (req.method == "GET") {
      reply.reset(manager.get(qreq));
    } else {
      QByteArray body(req.body.data(), body_size);
      reply.reset(manager.sendCustomRequest(qreq, QByteArray::fromStdString(req.method), body));
    }

    QEventLoop loop;
    QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
    if (!reply->isFinished()) {
      loop.exec();
    }

    HttpResponse out;
    out.status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    for (const auto& header_name : reply->rawHeaderList()) {
      out.headers.emplace_back(header_name.toStdString(),
                               reply->rawHeader(header_name).toStdString());
    }
    const QByteArray data = reply->readAll();
    out.body.assign(data.constData(), static_cast<size_t>(data.size()));

    const auto err = reply->error();
    const auto err_str = reply->errorString().toStdString();
    if (out.status == 0 && err != QNetworkReply::NoError) {
      throw std::runtime_error("thoon/qt: network error: " + err_str);
    }
    return out;
  };
}

}  // namespace thoon::qt

#endif  // defined(THOON_WITH_QT) || defined(QT_NETWORK_LIB)
