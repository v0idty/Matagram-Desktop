/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "ui/userpic_view.h"

#include "ui/image/image_prepare.h"
#include "ui/empty_userpic.h"
#include "ui/painter.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QStandardPaths>
#include <QtGui/QPainterPath>

#include <cmath>

namespace Ui {
namespace {

constexpr auto kPeek = 0.3; // Tunable. Strip width to the left of the userpic.
constexpr auto kCover = 0.5; // Tunable. How far the image reaches into the userpic.
constexpr auto kPivotY = 0.75; // Tunable. Rotation point, fraction of size down.
constexpr auto kCard1Scale = 0.82; // Tunable.
constexpr auto kCard1Angle = -9.; // Tunable.
constexpr auto kCard1Radius = 0.22; // Tunable. Less rounded than the userpic.
constexpr auto kCard1Opacity = 0.5; // Tunable.
constexpr auto kCard2Scale = 0.7; // Tunable.
constexpr auto kCard2Angle = -16.; // Tunable.
constexpr auto kCard2Radius = 0.16; // Tunable. Even less rounded.
constexpr auto kCard2Opacity = 0.3; // Tunable.
constexpr auto kGap = 0.02; // Tunable.

constexpr auto kMataShapes = 10;
int MataShapeValue = -1;

[[nodiscard]] QString MataShapePath() {
	return QStandardPaths::writableLocation(
		QStandardPaths::AppConfigLocation) + u"/mata_avatar_shape"_q;
}

// Same order and geometry as MaterialGramShapes in the Android client.
[[nodiscard]] QPainterPath MataPath(int shape, float64 size) {
	auto path = QPainterPath();
	const auto r = size / 2.;
	const auto pi = 3.14159265358979323846;
	const auto lobes = [&](int n, float64 amp, float64 sharp, float64 rot) {
		for (auto i = 0; i != 360; ++i) {
			const auto a = 2 * pi * i / 360;
			const auto bump = std::pow(
				(1. + std::cos(n * (a - rot * pi / 180))) / 2.,
				sharp);
			const auto k = r * (1. - amp + amp * bump);
			const auto point = QPointF(r + k * std::cos(a), r + k * std::sin(a));
			i ? path.lineTo(point) : path.moveTo(point);
		}
		path.closeSubpath();
	};
	const auto polygon = [&](int n, float64 k) {
		const auto vertex = [&](int i) {
			const auto a = -pi / 2 + 2 * pi * i / n;
			return QPointF(r + k * std::cos(a), r + k * std::sin(a));
		};
		for (auto i = 0; i != n; ++i) {
			const auto v = vertex(i);
			const auto from = v + (vertex(i + n - 1) - v) * 0.2;
			const auto to = v + (vertex(i + 1) - v) * 0.2;
			i ? path.lineTo(from) : path.moveTo(from);
			path.quadTo(v, to);
		}
		path.closeSubpath();
	};
	const auto p = [&](float64 x, float64 y) {
		return QPointF(x * size, y * size);
	};
	switch (shape) {
	case 1: path.addRoundedRect(0, 0, size, size, size * .3, size * .3); break;
	case 2: path.addRoundedRect(0, 0, size, size, size * .02, size * .02); break;
	case 3: lobes(9, .10, 1., -90); break;
	case 4: lobes(4, .17, 1., 45); break;
	case 5: lobes(12, .16, 3., -90); break;
	case 6: lobes(8, .15, 2., -90); break;
	case 7: polygon(5, r * .98); break;
	case 8: polygon(6, r); break;
	case 9:
		path.moveTo(p(.5, .92));
		path.cubicTo(p(.05, .58), p(-.02, .30), p(.18, .14));
		path.cubicTo(p(.33, .02), p(.48, .12), p(.5, .28));
		path.cubicTo(p(.52, .12), p(.67, .02), p(.82, .14));
		path.cubicTo(p(1.02, .30), p(.95, .58), p(.5, .92));
		path.closeSubpath();
		break;
	default: path.addEllipse(0, 0, size, size); break;
	}
	return path;
}

[[nodiscard]] QImage MataMask(QImage image, int shape) {
	auto mask = QImage(image.size(), QImage::Format_ARGB32_Premultiplied);
	mask.fill(Qt::transparent);
	{
		auto p = QPainter(&mask);
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(Qt::white);
		p.drawPath(MataPath(shape, image.width()));
	}
	image = std::move(image).convertToFormat(
		QImage::Format_ARGB32_Premultiplied);
	const auto ratio = image.devicePixelRatio();
	image.setDevicePixelRatio(1.);
	{
		auto p = QPainter(&image);
		p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
		p.drawImage(0, 0, mask);
	}
	image.setDevicePixelRatio(ratio);
	return image;
}

} // namespace

int MataAvatarShape() {
	if (MataShapeValue < 0) {
		auto file = QFile(MataShapePath());
		const auto value = file.open(QIODevice::ReadOnly)
			? file.readAll().toInt()
			: 0;
		MataShapeValue = (value >= 0 && value < kMataShapes) ? value : 0;
	}
	return MataShapeValue;
}

void SetMataAvatarShape(int shape) {
	if (shape < 0 || shape >= kMataShapes) {
		return;
	}
	MataShapeValue = shape;
	QDir().mkpath(QStandardPaths::writableLocation(
		QStandardPaths::AppConfigLocation));
	auto file = QFile(MataShapePath());
	if (file.open(QIODevice::WriteOnly)) {
		file.write(QByteArray::number(shape));
	}
}

float64 ForumUserpicRadiusMultiplier() {
	return 0.3;
}

void PaintCommunityUserpicEffect(
		QPainter &p,
		CommunityUserpicEffect &cache,
		int x,
		int y,
		int size,
		QColor color) {
	if (size <= 0) {
		return;
	}
	const auto dpr = style::DevicePixelRatio();
	const auto version = style::PaletteVersion();
	const auto rgba = color.rgba();
	const auto peek = size * kPeek;
	const auto regenerate = cache.image.isNull()
		|| (cache.size != size)
		|| (cache.color != rgba)
		|| (cache.paletteVersion != version)
		|| (cache.dpr != dpr);
	if (regenerate) {
		cache.size = size;
		cache.color = rgba;
		cache.paletteVersion = version;
		cache.dpr = dpr;

		const auto imageW = int(std::ceil((peek + size * kCover) * dpr));
		const auto imageH = int(std::ceil(size * dpr));
		if (cache.image.size() != QSize(imageW, imageH)) {
			cache.image = QImage(
				QSize(imageW, imageH),
				QImage::Format_ARGB32_Premultiplied);
		}
		cache.image.setDevicePixelRatio(dpr);
		cache.image.fill(Qt::transparent);

		auto q = QPainter(&cache.image);
		auto hq = PainterHighQualityEnabler(q);
		const auto gap = size * kGap;
		const auto rounding = Ui::ForumUserpicRadiusMultiplier();

		// The userpic and every card share a pivot on the userpic's left edge
		// where its bottom-left rounding starts; each card is pinned there and
		// rotated, so only its top-left corner peeks out to the left.
		const auto pivot = QPointF(peek, size * kPivotY);
		const auto card = [&](
				float64 scale,
				float64 round,
				float64 angle,
				float64 grow) {
			const auto side = size * scale;
			const auto radius = side * round;
			const auto top = pivot.y() - (side - radius);
			q.save();
			q.translate(pivot);
			q.rotate(angle);
			q.translate(-pivot);
			q.drawRoundedRect(
				QRectF(peek - grow, top - grow, side + 2 * grow, side + 2 * grow),
				radius + grow,
				radius + grow);
			q.restore();
		};

		q.setPen(Qt::NoPen);

		auto color2 = color;
		color2.setAlphaF(color.alphaF() * kCard2Opacity);
		q.setBrush(color2);
		card(kCard2Scale, kCard2Radius, kCard2Angle, 0.);

		// Carve a transparent gap, then draw card1 on top.
		q.setCompositionMode(QPainter::CompositionMode_Source);
		q.setBrush(Qt::transparent);
		card(kCard1Scale, kCard1Radius, kCard1Angle, gap);
		q.setCompositionMode(QPainter::CompositionMode_SourceOver);
		auto color1 = color;
		color1.setAlphaF(color.alphaF() * kCard1Opacity);
		q.setBrush(color1);
		card(kCard1Scale, kCard1Radius, kCard1Angle, 0.);

		// Carve the userpic gap at its real position; the userpic itself is
		// drawn by the caller into the hole.
		q.setCompositionMode(QPainter::CompositionMode_Source);
		q.setBrush(Qt::transparent);
		q.drawRoundedRect(
			QRectF(peek - gap, -gap, size + 2 * gap, size + 2 * gap),
			size * rounding + gap,
			size * rounding + gap);
	}
	p.drawImage(QPointF(x - peek, y), cache.image);
}

bool PeerUserpicLoading(const PeerUserpicView &view) {
	return view.cloud && view.cloud->isNull();
}

void ValidateUserpicCache(
		PeerUserpicView &view,
		const QImage *cloud,
		const EmptyUserpic *empty,
		int size,
		PeerUserpicShape shape) {
	Expects(cloud != nullptr || empty != nullptr);

	const auto full = QSize(size, size);
	const auto version = style::PaletteVersion();
	const auto shapeValue = static_cast<uint32>(shape) & 3;
	const auto mata = (shape == PeerUserpicShape::Circle
		|| shape == PeerUserpicShape::Auto) ? MataAvatarShape() : 0;
	const auto regenerate = (view.cached.size() != QSize(size, size))
		|| (view.mata != mata)
		|| (view.shape != shapeValue)
		|| (cloud && !view.empty.null())
		|| (empty && empty != view.empty.get())
		|| (empty && view.paletteVersion != version);
	if (!regenerate) {
		return;
	}
	view.empty = empty;
	view.shape = shapeValue;
	view.mata = mata;
	view.paletteVersion = version;

	if (cloud) {
		view.cached = cloud->scaled(
			full,
			Qt::IgnoreAspectRatio,
			Qt::SmoothTransformation);
		if (shape == PeerUserpicShape::Monoforum) {
			view.cached = Ui::ApplyMonoforumShape(std::move(view.cached));
		} else if (shape == PeerUserpicShape::Forum) {
			view.cached = Images::Round(
				std::move(view.cached),
				Images::CornersMask(size
					* Ui::ForumUserpicRadiusMultiplier()
					/ style::DevicePixelRatio()));
		} else if (mata) {
			view.cached = MataMask(std::move(view.cached), mata);
		} else {
			view.cached = Images::Circle(std::move(view.cached));
		}
	} else {
		if (view.cached.size() != full) {
			view.cached = QImage(full, QImage::Format_ARGB32_Premultiplied);
		}
		view.cached.fill(Qt::transparent);

		auto p = QPainter(&view.cached);
		if (shape == PeerUserpicShape::Monoforum) {
			empty->paintMonoforum(p, 0, 0, size, size);
		} else if (shape == PeerUserpicShape::Forum) {
			empty->paintRounded(
				p,
				0,
				0,
				size,
				size,
				size * Ui::ForumUserpicRadiusMultiplier());
		} else if (mata) {
			empty->paintRounded(p, 0, 0, size, size, 0);
			p.end();
			view.cached = MataMask(std::move(view.cached), mata);
		} else {
			empty->paintCircle(p, 0, 0, size, size);
		}
	}
}

} // namespace Ui
