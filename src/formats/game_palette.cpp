#include "formats/game_palette.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include <QFileInfo>
#include <QHash>

#include "formats/lmp_image.h"
#include "formats/pcx_image.h"

namespace {
QString file_ext_lower(const QString& name) {
	const QString lower = name.toLower();
	const int dot = lower.lastIndexOf('.');
	return dot >= 0 ? lower.mid(dot + 1) : QString();
}

bool extract_m8_palette(const QByteArray& bytes, QVector<QRgb>* out_palette, QString* error) {
	constexpr int kPaletteOffset = 260;
	constexpr int kPaletteBytes = 256 * 3;
	if (bytes.size() < kPaletteOffset + kPaletteBytes) {
		if (error) {
			*error = "M8 texture is too small to contain a 256-color palette.";
		}
		return false;
	}
	out_palette->clear();
	out_palette->reserve(256);
	for (int i = 0; i < 256; ++i) {
		const int off = kPaletteOffset + i * 3;
		const auto r = static_cast<uchar>(bytes[off + 0]);
		const auto g = static_cast<uchar>(bytes[off + 1]);
		const auto b = static_cast<uchar>(bytes[off + 2]);
		out_palette->push_back(qRgba(r, g, b, 255));
	}
	return true;
}

bool extract_swl_palette(const QByteArray& bytes, QVector<QRgb>* out_palette, QString* error) {
	constexpr int kPaletteOffset = 72;
	constexpr int kPaletteBytes = 256 * 4;
	if (bytes.size() < kPaletteOffset + kPaletteBytes) {
		if (error) {
			*error = "SWL texture is too small to contain a 256-color palette.";
		}
		return false;
	}
	out_palette->clear();
	out_palette->reserve(256);
	for (int i = 0; i < 256; ++i) {
		const int off = kPaletteOffset + i * 4;
		const auto r = static_cast<uchar>(bytes[off + 0]);
		const auto g = static_cast<uchar>(bytes[off + 1]);
		const auto b = static_cast<uchar>(bytes[off + 2]);
		const auto a = static_cast<uchar>(bytes[off + 3]);
		out_palette->push_back(qRgba(r, g, b, a == 0 ? 255 : a));
	}
	return true;
}

bool extract_tga_palette(const QByteArray& bytes, QVector<QRgb>* out_palette, QString* error) {
	if (bytes.size() < 18) {
		if (error) {
			*error = "TGA header too small.";
		}
		return false;
	}
	const auto* data = reinterpret_cast<const uchar*>(bytes.constData());
	const quint8 color_map_type = data[1];
	const quint16 color_map_first = static_cast<quint16>(data[3] | (data[4] << 8u));
	const quint16 color_map_length = static_cast<quint16>(data[5] | (data[6] << 8u));
	const quint8 entry_bits = data[7];
	const quint8 id_length = data[0];
	if (color_map_type != 1 || color_map_length == 0) {
		if (error) {
			*error = "TGA does not contain a color map.";
		}
		return false;
	}
	const int entry_bytes = (static_cast<int>(entry_bits) + 7) / 8;
	if (entry_bytes != 2 && entry_bytes != 3 && entry_bytes != 4) {
		if (error) {
			*error = "Unsupported TGA color map entry size.";
		}
		return false;
	}
	const int palette_size = qMax(256, static_cast<int>(color_map_first) + static_cast<int>(color_map_length));
	const int pos = 18 + static_cast<int>(id_length);
	const int palette_bytes = static_cast<int>(color_map_length) * entry_bytes;
	if (pos < 18 || pos + palette_bytes > bytes.size()) {
		if (error) {
			*error = "TGA color map exceeds file size.";
		}
		return false;
	}

	out_palette->clear();
	out_palette->resize(256);
	for (int i = 0; i < out_palette->size(); ++i) {
		(*out_palette)[i] = qRgba(0, 0, 0, 255);
	}
	for (int i = 0; i < static_cast<int>(color_map_length); ++i) {
		const int palette_index = static_cast<int>(color_map_first) + i;
		if (palette_index < 0 || palette_index >= 256 || palette_index >= palette_size) {
			continue;
		}
		const uchar* p = data + pos + (i * entry_bytes);
		QRgb color = qRgba(0, 0, 0, 255);
		if (entry_bytes == 4) {
			color = qRgba(p[2], p[1], p[0], p[3]);
		} else if (entry_bytes == 3) {
			color = qRgba(p[2], p[1], p[0], 255);
		} else {
			const quint16 v = static_cast<quint16>(p[0] | (p[1] << 8u));
			const int b5 = (v >> 0) & 0x1f;
			const int g5 = (v >> 5) & 0x1f;
			const int r5 = (v >> 10) & 0x1f;
			color = qRgba((r5 * 255 + 15) / 31, (g5 * 255 + 15) / 31, (b5 * 255 + 15) / 31, 255);
		}
		(*out_palette)[palette_index] = color;
	}
	return true;
}

bool extract_mip_lmp_trailer_palette(const QByteArray& bytes, QVector<QRgb>* out_palette, QString* error) {
	if (bytes.size() < 2 + 256 * 3) {
		if (error) {
			*error = "Payload is too small to contain an embedded palette.";
		}
		return false;
	}
	for (int trailer_start = qMax(0, bytes.size() - (2 + 256 * 3 + 2));
	     trailer_start <= bytes.size() - (2 + 256 * 3);
	     ++trailer_start) {
		const auto count = static_cast<quint16>(static_cast<uchar>(bytes[trailer_start + 0]) |
		                                        (static_cast<uchar>(bytes[trailer_start + 1]) << 8u));
		if (count != 256) {
			continue;
		}
		out_palette->clear();
		out_palette->reserve(256);
		const int rgb_start = trailer_start + 2;
		for (int i = 0; i < 256; ++i) {
			const int off = rgb_start + i * 3;
			const auto r = static_cast<uchar>(bytes[off + 0]);
			const auto g = static_cast<uchar>(bytes[off + 1]);
			const auto b = static_cast<uchar>(bytes[off + 2]);
			out_palette->push_back(qRgba(r, g, b, 255));
		}
		return true;
	}
	if (error) {
		*error = "No embedded 256-color palette trailer was found.";
	}
	return false;
}

int perceptual_distance(QRgb a, QRgb b) {
	const int dr = qRed(a) - qRed(b);
	const int dg = qGreen(a) - qGreen(b);
	const int db = qBlue(a) - qBlue(b);
	return 30 * dr * dr + 59 * dg * dg + 11 * db * db;
}

int nearest_palette_index(QRgb color, const QVector<QRgb>& palette, int max_index, QHash<quint32, int>* cache) {
	const int capped_max = qBound(0, max_index, palette.size() - 1);
	const quint32 key = (static_cast<quint32>(qRed(color)) << 16u) |
	                    (static_cast<quint32>(qGreen(color)) << 8u) |
	                    static_cast<quint32>(qBlue(color));
	if (cache && cache->contains(key)) {
		return cache->value(key);
	}

	int best = 0;
	int best_dist = std::numeric_limits<int>::max();
	for (int i = 0; i <= capped_max; ++i) {
		const int dist = perceptual_distance(color, palette[i]);
		if (dist < best_dist) {
			best_dist = dist;
			best = i;
			if (dist == 0) {
				break;
			}
		}
	}
	if (cache) {
		cache->insert(key, best);
	}
	return best;
}
}  // namespace

namespace PakFu::Palettes {

PaletteMode parse_palette_mode(const QString& text, PaletteMode fallback) {
	QString key = text.trimmed().toLower();
	if (key == "auto" || key.isEmpty()) {
		return PaletteMode::Auto;
	}
	if (key == "adaptive") {
		return PaletteMode::Adaptive;
	}
	if (key == "quake" || key == "quake1" || key == "q1") {
		return PaletteMode::Quake1;
	}
	if (key == "quake2" || key == "q2") {
		return PaletteMode::Quake2;
	}
	if (key == "embedded") {
		return PaletteMode::Embedded;
	}
	if (key == "game") {
		return PaletteMode::Game;
	}
	return fallback;
}

QString palette_mode_key(PaletteMode mode) {
	switch (mode) {
		case PaletteMode::Auto:
			return "auto";
		case PaletteMode::Adaptive:
			return "adaptive";
		case PaletteMode::Quake1:
			return "quake1";
		case PaletteMode::Quake2:
			return "quake2";
		case PaletteMode::Embedded:
			return "embedded";
		case PaletteMode::Game:
			return "game";
	}
	return "auto";
}

bool extract_embedded_palette_256(const QByteArray& bytes,
                                  const QString& file_name,
                                  QVector<QRgb>* out_palette,
                                  QString* error) {
	if (error) {
		error->clear();
	}
	if (!out_palette) {
		if (error) {
			*error = "Invalid palette output pointer.";
		}
		return false;
	}
	out_palette->clear();
	const QString ext = file_ext_lower(QFileInfo(file_name).fileName());
	if (ext == "pcx") {
		return extract_pcx_palette_256(bytes, out_palette, error);
	}
	if (ext == "lmp") {
		if (extract_lmp_palette_256(bytes, out_palette, nullptr)) {
			return true;
		}
		return extract_mip_lmp_trailer_palette(bytes, out_palette, error);
	}
	if (ext == "mip") {
		return extract_mip_lmp_trailer_palette(bytes, out_palette, error);
	}
	if (ext == "m8") {
		return extract_m8_palette(bytes, out_palette, error);
	}
	if (ext == "swl") {
		return extract_swl_palette(bytes, out_palette, error);
	}
	if (ext == "tga") {
		return extract_tga_palette(bytes, out_palette, error);
	}
	if (error) {
		*error = QString("No embedded palette extractor is available for .%1.").arg(ext);
	}
	return false;
}

const QVector<QRgb>* select_palette(PaletteMode mode,
                                    const QString& output_format,
                                    const PaletteSet& palettes,
                                    const QVector<QRgb>* embedded_palette,
                                    QString* description) {
	if (description) {
		description->clear();
	}
	PaletteMode effective = mode;
	const QString fmt = output_format.trimmed().toLower();
	if (effective == PaletteMode::Auto) {
		if (fmt == "wal") {
			effective = PaletteMode::Quake2;
		} else if (fmt == "mip" || fmt == "lmp") {
			effective = PaletteMode::Quake1;
		} else {
			effective = PaletteMode::Adaptive;
		}
	}

	const QVector<QRgb>* selected = nullptr;
	switch (effective) {
		case PaletteMode::Quake1:
			selected = palettes.quake1.size() == 256 ? &palettes.quake1 : nullptr;
			if (description) {
				*description = palettes.quake1_source.isEmpty() ? "Quake gfx/palette.lmp" : palettes.quake1_source;
			}
			break;
		case PaletteMode::Quake2:
			selected = palettes.quake2.size() == 256 ? &palettes.quake2 : nullptr;
			if (description) {
				*description = palettes.quake2_source.isEmpty() ? "Quake II pics/colormap.pcx" : palettes.quake2_source;
			}
			break;
		case PaletteMode::Embedded:
			selected = (embedded_palette && embedded_palette->size() == 256) ? embedded_palette : nullptr;
			if (description) {
				*description = "Source embedded palette";
			}
			break;
		case PaletteMode::Game:
			selected = palettes.game.size() == 256 ? &palettes.game : nullptr;
			if (description) {
				*description = palettes.game_source.isEmpty() ? "Active game palette" : palettes.game_source;
			}
			break;
		case PaletteMode::Adaptive:
		case PaletteMode::Auto:
			break;
	}
	return selected;
}

QImage remap_to_palette(const QImage& source,
                        const QVector<QRgb>& target_palette,
                        const RemapOptions& options,
                        QString* error) {
	if (error) {
		error->clear();
	}
	if (source.isNull()) {
		if (error) {
			*error = "Source image is empty.";
		}
		return {};
	}
	if (target_palette.size() != 256) {
		if (error) {
			*error = "Target palette must contain 256 colors.";
		}
		return {};
	}

	const QImage src = source.convertToFormat(QImage::Format_ARGB32);
	QImage out(src.size(), QImage::Format_Indexed8);
	QList<QRgb> color_table;
	color_table.reserve(target_palette.size());
	for (const QRgb color : target_palette) {
		color_table.push_back(color);
	}
	out.setColorTable(color_table);

	const int max_opaque = options.protect_fullbright_indexes ? 223 : (options.reserve_transparent_index ? 254 : 255);
	const int alpha_cutoff = qBound(0, options.alpha_threshold, 255);
	QHash<quint32, int> cache;
	cache.reserve(2048);

	const int w = src.width();
	const int h = src.height();
	QVector<float> err_curr((w + 2) * 3, 0.0f);
	QVector<float> err_next((w + 2) * 3, 0.0f);

	for (int y = 0; y < h; ++y) {
		std::fill(err_next.begin(), err_next.end(), 0.0f);
		const auto* src_row = reinterpret_cast<const QRgb*>(src.constScanLine(y));
		auto* dst_row = out.scanLine(y);
		for (int x = 0; x < w; ++x) {
			const QRgb pixel = src_row[x];
			if (options.reserve_transparent_index && qAlpha(pixel) <= alpha_cutoff) {
				dst_row[x] = 255;
				continue;
			}

			const int err_index = (x + 1) * 3;
			const int r = qBound(0, static_cast<int>(std::round(qRed(pixel) + err_curr[err_index + 0])), 255);
			const int g = qBound(0, static_cast<int>(std::round(qGreen(pixel) + err_curr[err_index + 1])), 255);
			const int b = qBound(0, static_cast<int>(std::round(qBlue(pixel) + err_curr[err_index + 2])), 255);
			const QRgb adjusted = qRgb(r, g, b);
			const int idx = nearest_palette_index(adjusted, target_palette, max_opaque, &cache);
			dst_row[x] = static_cast<uchar>(idx);

			if (!options.dither) {
				continue;
			}

			const QRgb chosen = target_palette[idx];
			const float er = static_cast<float>(r - qRed(chosen));
			const float eg = static_cast<float>(g - qGreen(chosen));
			const float eb = static_cast<float>(b - qBlue(chosen));
			auto add_error = [&](QVector<float>* buf, int px, float weight) {
				const int base = (px + 1) * 3;
				(*buf)[base + 0] += er * weight;
				(*buf)[base + 1] += eg * weight;
				(*buf)[base + 2] += eb * weight;
			};
			if (x + 1 < w) {
				add_error(&err_curr, x + 1, 7.0f / 16.0f);
			}
			if (y + 1 < h) {
				if (x > 0) {
					add_error(&err_next, x - 1, 3.0f / 16.0f);
				}
				add_error(&err_next, x, 5.0f / 16.0f);
				if (x + 1 < w) {
					add_error(&err_next, x + 1, 1.0f / 16.0f);
				}
			}
		}
		err_curr.swap(err_next);
	}

	return out;
}

}  // namespace PakFu::Palettes
