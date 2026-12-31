#pragma once

// Optional Qt Network transport adapter for thoon::Client.
// Guarded so including this header without Qt enabled is a safe no-op.
// Enable by compiling with -DTHOON_WITH_QT (or linking Qt::Network which defines QT_NETWORK_LIB).

#if defined(THOON_WITH_QT) || defined(QT_NETWORK_LIB)

#include "thoon/thoon.hpp"

#include <QByteArray>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <stdexcept>
#include <string>

namespace thoon::qt {

inline HttpTransport make_transport(QNetworkAccessManager& manager) {
  return [&manager](const HttpRequest& req) -> HttpResponse {
    QNetworkRequest qreq(QUrl(QString::fromStdString(req.url)));
    qreq.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                      QNetworkRequest::NoLessSafeRedirectPolicy);
    for (const auto& [k, v] : req.headers) {
      qreq.setRawHeader(QByteArray::fromStdString(k), QByteArray::fromStdString(v));
    }

    QNetworkReply* reply = nullptr;
    if (req.method == "POST") {
      QByteArray body(req.body.data(), static_cast<int>(req.body.size()));
      reply = manager.post(qreq, body);
    } else if (req.method == "GET") {
      reply = manager.get(qreq);
    } else {
      QByteArray body(req.body.data(), static_cast<int>(req.body.size()));
      reply = manager.sendCustomRequest(qreq, QByteArray::fromStdString(req.method), body);
    }

    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();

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
    reply->deleteLater();
    if (out.status == 0 && err != QNetworkReply::NoError) {
      throw std::runtime_error("thoon/qt: network error: " + err_str);
    }
    return out;
  };
}

}  // namespace thoon::qt

#endif  // defined(THOON_WITH_QT) || defined(QT_NETWORK_LIB)
