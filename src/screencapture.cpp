#include "screencapture.h"
#include <QScreen>
#include <QApplication>
#include <QBuffer>
#include <QDebug>
#include <QPainter>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif

#if defined(Q_OS_MAC) || defined(Q_OS_MACOS)
#include <CoreGraphics/CoreGraphics.h>
#endif

ScreenCapture::ScreenCapture(QObject* parent) : QObject(parent) {}

QPixmap ScreenCapture::captureFullScreen(void* overlayHwnd) {
    Q_UNUSED(overlayHwnd)

#if defined(Q_OS_MAC) || defined(Q_OS_MACOS)
    // Qt's grabWindow(0) is broken on macOS 12+ — it always returns only the
    // desktop wallpaper, even with Screen Recording permission fully granted.
    // Use native CoreGraphics CGWindowListCreateImage instead, which correctly
    // captures all open windows (Chrome, Safari, Xcode, Terminal, etc.)
    // when Screen Recording permission is active.

    if (!CGPreflightScreenCaptureAccess()) {
        qWarning() << "[ScreenCapture] macOS Screen Recording permission is NOT active. Prompting...";
        CGRequestScreenCaptureAccess();
        // Return empty — user must grant permission and restart app
        return QPixmap();
    }

    // Capture all on-screen windows using CoreGraphics
    CGImageRef cgImg = CGWindowListCreateImage(
        CGRectInfinite,
        kCGWindowListOptionOnScreenOnly,
        kCGNullWindowID,
        kCGWindowImageDefault
    );

    if (!cgImg) {
        qWarning() << "[ScreenCapture] CGWindowListCreateImage returned null. Permission may still be pending.";
        return QPixmap();
    }

    // Convert CGImageRef to QPixmap via QImage
    size_t width  = CGImageGetWidth(cgImg);
    size_t height = CGImageGetHeight(cgImg);

    QImage img(static_cast<int>(width), static_cast<int>(height), QImage::Format_RGBA8888);
    img.fill(Qt::transparent);

    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        img.bits(),
        width, height,
        8,
        img.bytesPerLine(),
        colorSpace,
        kCGImageAlphaPremultipliedLast | kCGBitmapByteOrder32Big
    );

    if (ctx) {
        CGContextDrawImage(ctx, CGRectMake(0, 0, width, height), cgImg);
        CGContextRelease(ctx);
    }
    CGColorSpaceRelease(colorSpace);
    CGImageRelease(cgImg);

    if (img.isNull()) return QPixmap();

    // Scale down if too large (keep memory reasonable)
    QPixmap result = QPixmap::fromImage(img);
    if (result.width() > 1920)
        result = result.scaledToWidth(1920, Qt::SmoothTransformation);

    m_lastCapture = result;
    emit screenshotTaken(result);
    return result;

#else
    // Windows / Linux: Qt's grabWindow works correctly here
    QList<QScreen*> screens = QApplication::screens();
    if (screens.isEmpty()) return QPixmap();

    QPixmap result;
    if (screens.size() == 1) {
        result = screens[0]->grabWindow(0);
    } else {
        // Multiple screens: combine side-by-side
        int totalWidth = 0, maxHeight = 0;
        QList<QPixmap> shots;

        for (QScreen* screen : screens) {
            QPixmap screenShot = screen->grabWindow(0);
            if (screenShot.width() > 1280)
                screenShot = screenShot.scaledToWidth(1280, Qt::SmoothTransformation);
            shots.append(screenShot);
            totalWidth += screenShot.width();
            maxHeight = qMax(maxHeight, screenShot.height());
        }

        result = QPixmap(totalWidth, maxHeight);
        result.fill(Qt::black);
        QPainter painter(&result);
        int x = 0;
        for (const QPixmap& shot : shots) {
            painter.drawPixmap(x, 0, shot);
            x += shot.width();
        }
        painter.end();
    }

    m_lastCapture = result;
    emit screenshotTaken(result);
    return result;
#endif
}

QString ScreenCapture::pixmapToBase64(const QPixmap& pixmap, int quality) {
    if (pixmap.isNull()) return QString();

    QByteArray ba;
    QBuffer buffer(&ba);
    buffer.open(QIODevice::WriteOnly);
    pixmap.save(&buffer, "JPEG", quality);
    buffer.close();

    return QString::fromLatin1(ba.toBase64());
}
