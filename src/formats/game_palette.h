#pragma once

#include <QByteArray>
#include <QImage>
#include <QRgb>
#include <QString>
#include <QVector>

namespace PakFu::Palettes {

enum class PaletteMode {
	Auto,
	Adaptive,
	Quake1,
	Quake2,
	Embedded,
	Game,
};

struct PaletteSet {
	QVector<QRgb> quake1;
	QVector<QRgb> quake2;
	QVector<QRgb> game;
	QString quake1_source;
	QString quake2_source;
	QString game_source;
};

struct RemapOptions {
	bool dither = true;
	int alpha_threshold = 127;
	bool reserve_transparent_index = true;
	bool protect_fullbright_indexes = true;
};

[[nodiscard]] PaletteMode parse_palette_mode(const QString& text, PaletteMode fallback = PaletteMode::Auto);
[[nodiscard]] QString palette_mode_key(PaletteMode mode);

[[nodiscard]] bool extract_embedded_palette_256(const QByteArray& bytes,
                                                const QString& file_name,
                                                QVector<QRgb>* out_palette,
                                                QString* error = nullptr);

[[nodiscard]] const QVector<QRgb>* select_palette(PaletteMode mode,
                                                  const QString& output_format,
                                                  const PaletteSet& palettes,
                                                  const QVector<QRgb>* embedded_palette,
                                                  QString* description = nullptr);

[[nodiscard]] QImage remap_to_palette(const QImage& source,
                                      const QVector<QRgb>& target_palette,
                                      const RemapOptions& options,
                                      QString* error = nullptr);

}  // namespace PakFu::Palettes
