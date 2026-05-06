#include "ui/game_icons.h"

#include <algorithm>
#include <array>
#include <cmath>

#include <QBrush>
#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QHash>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QPointF>
#include <QPolygonF>
#include <QRectF>
#include <QString>

namespace {
constexpr double kPi = 3.14159265358979323846;

enum class Mark {
	Ring,
	Slash,
	Cross,
	Hex,
	Triangle,
	Star,
	Bolt,
	Shield,
	Saber,
	Delta,
	Grid,
	Orbit,
	Dots,
	Crown,
	Eye,
};

struct IconSpec {
	QString glyph;
	QColor top;
	QColor bottom;
	QColor foreground;
	QColor accent;
	Mark mark = Mark::Ring;
};

QColor alpha(QColor color, int value) {
	color.setAlpha(value);
	return color;
}

QPolygonF regular_polygon(const QPointF& center, double radius, int sides, double rotation = -kPi / 2.0) {
	QPolygonF polygon;
	polygon.reserve(sides);
	for (int i = 0; i < sides; ++i) {
		const double a = rotation + (2.0 * kPi * i / sides);
		polygon << QPointF(center.x() + std::cos(a) * radius, center.y() + std::sin(a) * radius);
	}
	return polygon;
}

QPolygonF star_polygon(const QPointF& center, double outer_radius, double inner_radius) {
	QPolygonF polygon;
	polygon.reserve(10);
	for (int i = 0; i < 10; ++i) {
		const double radius = (i % 2 == 0) ? outer_radius : inner_radius;
		const double a = -kPi / 2.0 + (kPi * i / 5.0);
		polygon << QPointF(center.x() + std::cos(a) * radius, center.y() + std::sin(a) * radius);
	}
	return polygon;
}

void draw_mark(QPainter& painter, const IconSpec& spec, const QRectF& r) {
	const QPointF c = r.center();
	const qreal s = r.width();
	QPen pen(alpha(spec.accent, 170), s * 0.075, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
	QBrush brush(alpha(spec.accent, 72));

	painter.setPen(pen);
	painter.setBrush(Qt::NoBrush);

	switch (spec.mark) {
		case Mark::Ring:
			painter.drawEllipse(r.adjusted(s * 0.08, s * 0.08, -s * 0.08, -s * 0.08));
			painter.drawLine(QPointF(c.x() + s * 0.13, c.y() + s * 0.13),
			                 QPointF(c.x() + s * 0.32, c.y() + s * 0.32));
			break;
		case Mark::Slash:
			painter.drawLine(QPointF(r.left() + s * 0.16, r.bottom() - s * 0.14),
			                 QPointF(r.right() - s * 0.12, r.top() + s * 0.16));
			painter.setPen(QPen(alpha(spec.foreground, 130), s * 0.035, Qt::SolidLine, Qt::RoundCap));
			painter.drawLine(QPointF(r.left() + s * 0.30, r.bottom() - s * 0.10),
			                 QPointF(r.right() - s * 0.22, r.top() + s * 0.24));
			break;
		case Mark::Cross:
			painter.drawLine(QPointF(c.x(), r.top() + s * 0.10), QPointF(c.x(), r.bottom() - s * 0.10));
			painter.drawLine(QPointF(r.left() + s * 0.10, c.y()), QPointF(r.right() - s * 0.10, c.y()));
			break;
		case Mark::Hex:
			painter.setBrush(brush);
			painter.drawPolygon(regular_polygon(c, s * 0.39, 6));
			break;
		case Mark::Triangle:
			painter.setBrush(brush);
			painter.drawPolygon(regular_polygon(c, s * 0.43, 3));
			break;
		case Mark::Star:
			painter.setBrush(brush);
			painter.drawPolygon(star_polygon(c, s * 0.42, s * 0.18));
			break;
		case Mark::Bolt: {
			QPolygonF bolt;
			bolt << QPointF(c.x() + s * 0.04, r.top() + s * 0.06)
			     << QPointF(r.left() + s * 0.20, c.y() + s * 0.05)
			     << QPointF(c.x() - s * 0.02, c.y() + s * 0.05)
			     << QPointF(c.x() - s * 0.08, r.bottom() - s * 0.06)
			     << QPointF(r.right() - s * 0.18, c.y() - s * 0.10)
			     << QPointF(c.x() + s * 0.06, c.y() - s * 0.10);
			painter.setBrush(brush);
			painter.drawPolygon(bolt);
			break;
		}
		case Mark::Shield: {
			QPainterPath path;
			path.moveTo(c.x(), r.top() + s * 0.08);
			path.lineTo(r.right() - s * 0.13, r.top() + s * 0.20);
			path.cubicTo(r.right() - s * 0.17, c.y() + s * 0.22, c.x(), r.bottom() - s * 0.05, c.x(), r.bottom() - s * 0.05);
			path.cubicTo(c.x(), r.bottom() - s * 0.05, r.left() + s * 0.17, c.y() + s * 0.22, r.left() + s * 0.13, r.top() + s * 0.20);
			path.closeSubpath();
			painter.setBrush(brush);
			painter.drawPath(path);
			break;
		}
		case Mark::Saber:
			painter.drawLine(QPointF(r.left() + s * 0.23, r.bottom() - s * 0.10),
			                 QPointF(r.right() - s * 0.18, r.top() + s * 0.13));
			painter.setPen(QPen(alpha(spec.foreground, 150), s * 0.035, Qt::SolidLine, Qt::RoundCap));
			painter.drawLine(QPointF(r.left() + s * 0.17, r.top() + s * 0.25),
			                 QPointF(r.right() - s * 0.22, r.bottom() - s * 0.16));
			break;
		case Mark::Delta:
			painter.drawPolygon(regular_polygon(c, s * 0.41, 3));
			painter.drawLine(QPointF(c.x(), r.top() + s * 0.17), QPointF(c.x(), r.bottom() - s * 0.13));
			break;
		case Mark::Grid:
			for (int i = 1; i <= 3; ++i) {
				const qreal x = r.left() + s * i / 4.0;
				const qreal y = r.top() + s * i / 4.0;
				painter.drawLine(QPointF(x, r.top() + s * 0.13), QPointF(x, r.bottom() - s * 0.13));
				painter.drawLine(QPointF(r.left() + s * 0.13, y), QPointF(r.right() - s * 0.13, y));
			}
			break;
		case Mark::Orbit:
			painter.drawEllipse(r.adjusted(s * 0.06, s * 0.22, -s * 0.06, -s * 0.22));
			painter.save();
			painter.translate(c);
			painter.rotate(-28.0);
			painter.drawEllipse(QRectF(-s * 0.41, -s * 0.17, s * 0.82, s * 0.34));
			painter.restore();
			painter.setBrush(spec.accent);
			painter.drawEllipse(QPointF(c.x() + s * 0.30, c.y() - s * 0.10), s * 0.055, s * 0.055);
			break;
		case Mark::Dots:
			painter.setBrush(brush);
			for (int i = 0; i < 5; ++i) {
				const double a = -kPi / 2.0 + i * 2.0 * kPi / 5.0;
				painter.drawEllipse(QPointF(c.x() + std::cos(a) * s * 0.29, c.y() + std::sin(a) * s * 0.29),
				                    s * 0.075,
				                    s * 0.075);
			}
			break;
		case Mark::Crown: {
			QPolygonF crown;
			crown << QPointF(r.left() + s * 0.12, c.y() + s * 0.18)
			      << QPointF(r.left() + s * 0.20, r.top() + s * 0.25)
			      << QPointF(c.x() - s * 0.11, c.y() + s * 0.03)
			      << QPointF(c.x(), r.top() + s * 0.12)
			      << QPointF(c.x() + s * 0.11, c.y() + s * 0.03)
			      << QPointF(r.right() - s * 0.20, r.top() + s * 0.25)
			      << QPointF(r.right() - s * 0.12, c.y() + s * 0.18)
			      << QPointF(r.right() - s * 0.16, r.bottom() - s * 0.16)
			      << QPointF(r.left() + s * 0.16, r.bottom() - s * 0.16);
			painter.setBrush(brush);
			painter.drawPolygon(crown);
			break;
		}
		case Mark::Eye: {
			QPainterPath eye;
			eye.moveTo(r.left() + s * 0.09, c.y());
			eye.cubicTo(r.left() + s * 0.24, r.top() + s * 0.18, r.right() - s * 0.24, r.top() + s * 0.18, r.right() - s * 0.09, c.y());
			eye.cubicTo(r.right() - s * 0.24, r.bottom() - s * 0.18, r.left() + s * 0.24, r.bottom() - s * 0.18, r.left() + s * 0.09, c.y());
			painter.setBrush(brush);
			painter.drawPath(eye);
			painter.setBrush(alpha(spec.foreground, 120));
			painter.drawEllipse(c, s * 0.10, s * 0.10);
			break;
		}
	}
}

IconSpec spec_for(GameId id) {
	switch (id) {
		case GameId::Quake:
			return {"Q", QColor("#33211f"), QColor("#171315"), QColor("#f1c15b"), QColor("#d38437"), Mark::Ring};
		case GameId::QuakeRerelease:
			return {"Q", QColor("#4a3027"), QColor("#181111"), QColor("#f3d48a"), QColor("#f08d33"), Mark::Star};
		case GameId::HalfLife:
			return {"HL", QColor("#f06a14"), QColor("#2b160d"), QColor("#fff2dc"), QColor("#ffbf42"), Mark::Ring};
		case GameId::Doom:
			return {"D", QColor("#7b1816"), QColor("#210d0d"), QColor("#ffe0a2"), QColor("#f15a36"), Mark::Slash};
		case GameId::Doom2:
			return {"D2", QColor("#8d1d17"), QColor("#25100c"), QColor("#ffe0a2"), QColor("#f08034"), Mark::Slash};
		case GameId::FinalDoom:
			return {"FD", QColor("#5f0e13"), QColor("#19080b"), QColor("#ffdb86"), QColor("#d6b142"), Mark::Star};
		case GameId::Heretic:
			return {"HE", QColor("#173d3a"), QColor("#0b1719"), QColor("#d9f0d6"), QColor("#77c184"), Mark::Cross};
		case GameId::Hexen:
			return {"HX", QColor("#244425"), QColor("#0d180f"), QColor("#e4dfaa"), QColor("#9eb953"), Mark::Hex};
		case GameId::Strife:
			return {"SF", QColor("#3b3b40"), QColor("#121316"), QColor("#f0e4d2"), QColor("#c74335"), Mark::Shield};
		case GameId::Quake2:
			return {"Q2", QColor("#6b351c"), QColor("#1a1010"), QColor("#ffdf9e"), QColor("#e9712b"), Mark::Slash};
		case GameId::Quake2Rerelease:
			return {"Q2", QColor("#7a3c1d"), QColor("#1c1110"), QColor("#ffe7b1"), QColor("#f19136"), Mark::Star};
		case GameId::Quake2RTX:
			return {"RTX", QColor("#0f2733"), QColor("#0c1014"), QColor("#dff8ff"), QColor("#4ec8ff"), Mark::Grid};
		case GameId::SiNGold:
			return {"SiN", QColor("#8f651c"), QColor("#1d1609"), QColor("#fff0b8"), QColor("#f3c449"), Mark::Triangle};
		case GameId::KingpinLifeOfCrime:
			return {"KP", QColor("#3d2b1c"), QColor("#120d0b"), QColor("#f3dba2"), QColor("#d39a3d"), Mark::Crown};
		case GameId::Daikatana:
			return {"DK", QColor("#8e1424"), QColor("#17120f"), QColor("#ffe5d8"), QColor("#67c15a"), Mark::Saber};
		case GameId::Anachronox:
			return {"AN", QColor("#25456c"), QColor("#111625"), QColor("#e6f1ff"), QColor("#8b82ff"), Mark::Orbit};
		case GameId::Heretic2:
			return {"H2", QColor("#1f4c3e"), QColor("#0d1514"), QColor("#d9f1da"), QColor("#76d09a"), Mark::Cross};
		case GameId::GravityBone:
			return {"GB", QColor("#7f551f"), QColor("#17100a"), QColor("#fff1bf"), QColor("#ffc04c"), Mark::Orbit};
		case GameId::ThirtyFlightsOfLoving:
			return {"30", QColor("#1c6c73"), QColor("#102022"), QColor("#fff4c6"), QColor("#f1c84c"), Mark::Triangle};
		case GameId::Quake3Arena:
			return {"Q3", QColor("#75211c"), QColor("#150f10"), QColor("#ffe0aa"), QColor("#ec513c"), Mark::Ring};
		case GameId::QuakeLive:
			return {"QL", QColor("#842a1f"), QColor("#171110"), QColor("#ffe8bf"), QColor("#ff8547"), Mark::Ring};
		case GameId::ReturnToCastleWolfenstein:
			return {"CW", QColor("#26384f"), QColor("#11161f"), QColor("#e8edf4"), QColor("#9aa8b8"), Mark::Shield};
		case GameId::WolfensteinEnemyTerritory:
			return {"ET", QColor("#4d5631"), QColor("#171a12"), QColor("#edf0d5"), QColor("#c7b56d"), Mark::Star};
		case GameId::JediOutcast:
			return {"JO", QColor("#17466f"), QColor("#101724"), QColor("#edf7ff"), QColor("#65c9ff"), Mark::Saber};
		case GameId::JediAcademy:
			return {"JA", QColor("#1c563b"), QColor("#101812"), QColor("#edfff6"), QColor("#76e295"), Mark::Saber};
		case GameId::StarTrekVoyagerEliteForce:
			return {"EF", QColor("#172b53"), QColor("#0d1424"), QColor("#f5ecd2"), QColor("#d6b35d"), Mark::Delta};
		case GameId::EliteForce2:
			return {"E2", QColor("#223060"), QColor("#0e1222"), QColor("#eef3ff"), QColor("#cf5650"), Mark::Delta};
		case GameId::Warsow:
			return {"WS", QColor("#103c4e"), QColor("#0b1418"), QColor("#dffaff"), QColor("#5ad7e5"), Mark::Bolt};
		case GameId::Warfork:
			return {"WF", QColor("#4f2357"), QColor("#12101a"), QColor("#fdeaff"), QColor("#69d6ef"), Mark::Bolt};
		case GameId::WorldOfPadman:
			return {"WoP", QColor("#8d2d6d"), QColor("#1b1020"), QColor("#fff0d6"), QColor("#ffd246"), Mark::Dots};
		case GameId::HeavyMetalFakk2:
			return {"F2", QColor("#642226"), QColor("#151316"), QColor("#f1e3d8"), QColor("#b8a28c"), Mark::Slash};
		case GameId::AmericanMcGeesAlice:
			return {"AM", QColor("#40213a"), QColor("#130d16"), QColor("#f3e6ee"), QColor("#c94d63"), Mark::Eye};
		case GameId::Quake4:
			return {"Q4", QColor("#444957"), QColor("#12141a"), QColor("#f1f4f8"), QColor("#df4d3d"), Mark::Ring};
		case GameId::Doom3:
			return {"D3", QColor("#5b2422"), QColor("#121315"), QColor("#f4e6db"), QColor("#df5a47"), Mark::Grid};
		case GameId::Doom3BFGEdition:
			return {"BFG", QColor("#33533c"), QColor("#101711"), QColor("#eff7e6"), QColor("#86d16f"), Mark::Bolt};
		case GameId::Prey:
			return {"PR", QColor("#602734"), QColor("#171014"), QColor("#ffe5d3"), QColor("#e0874f"), Mark::Orbit};
		case GameId::EnemyTerritoryQuakeWars:
			return {"QW", QColor("#485333"), QColor("#121812"), QColor("#f0ecd4"), QColor("#d78b35"), Mark::Grid};
	}
	return {"?", QColor("#3b3f48"), QColor("#14161a"), QColor("#f2f2f2"), QColor("#9aa7b5"), Mark::Ring};
}

QPixmap render_icon(GameId id, int size) {
	const IconSpec spec = spec_for(id);
	QPixmap pixmap(size, size);
	pixmap.fill(Qt::transparent);

	QPainter painter(&pixmap);
	painter.setRenderHint(QPainter::Antialiasing, true);
	painter.setRenderHint(QPainter::TextAntialiasing, true);

	const QRectF canvas(0, 0, size, size);
	const qreal pad = size * 0.075;
	const QRectF badge = canvas.adjusted(pad, pad, -pad, -pad);

	QPainterPath shadow;
	shadow.addRoundedRect(badge.translated(0, size * 0.045), size * 0.18, size * 0.18);
	painter.fillPath(shadow, alpha(QColor("#000000"), 68));

	QLinearGradient gradient(badge.topLeft(), badge.bottomRight());
	gradient.setColorAt(0.0, spec.top);
	gradient.setColorAt(1.0, spec.bottom);
	QPainterPath body;
	body.addRoundedRect(badge, size * 0.18, size * 0.18);
	painter.fillPath(body, gradient);

	painter.setPen(QPen(alpha(spec.foreground, 58), std::max<qreal>(1.0, size * 0.035)));
	painter.drawPath(body);

	draw_mark(painter, spec, badge.adjusted(size * 0.12, size * 0.12, -size * 0.12, -size * 0.12));

	QFont font;
	font.setBold(true);
	font.setStyleStrategy(QFont::PreferAntialias);
	int pixel_size = static_cast<int>(size * (spec.glyph.size() <= 1 ? 0.52 : spec.glyph.size() == 2 ? 0.43 : 0.34));
	font.setPixelSize(pixel_size);
	QFontMetricsF metrics(font);
	const QRectF text_rect = badge.adjusted(size * 0.08, size * 0.05, -size * 0.08, -size * 0.06);
	while (pixel_size > 8 && metrics.horizontalAdvance(spec.glyph) > text_rect.width()) {
		--pixel_size;
		font.setPixelSize(pixel_size);
		metrics = QFontMetricsF(font);
	}

	painter.setFont(font);
	painter.setPen(QPen(alpha(QColor("#000000"), 100), std::max<qreal>(1.0, size * 0.025)));
	painter.drawText(text_rect.translated(0, size * 0.025), Qt::AlignCenter, spec.glyph);
	painter.setPen(spec.foreground);
	painter.drawText(text_rect, Qt::AlignCenter, spec.glyph);

	return pixmap;
}
}  // namespace

namespace GameIcons {
QIcon icon(GameId id) {
	static QHash<int, QIcon> cache;
	const int key = static_cast<int>(id);
	if (cache.contains(key)) {
		return cache.value(key);
	}

	QIcon out;
	for (const int size : std::array<int, 7>{16, 20, 24, 28, 32, 40, 64}) {
		out.addPixmap(render_icon(id, size));
	}
	cache.insert(key, out);
	return out;
}

QSize list_icon_size() {
	return QSize(28, 28);
}

QSize combo_icon_size() {
	return QSize(22, 22);
}
}  // namespace GameIcons
