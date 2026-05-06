#include <cstdlib>
#include <iostream>

#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QTemporaryDir>

#include "conversion/asset_conversion.h"
#include "formats/game_palette.h"

namespace {
void require(bool ok, const char* message) {
	if (!ok) {
		std::cerr << message << "\n";
		std::exit(1);
	}
}

QVector<QRgb> tiny_palette() {
	QVector<QRgb> palette(256, qRgba(0, 0, 0, 255));
	palette[0] = qRgba(0, 0, 0, 255);
	palette[1] = qRgba(255, 255, 255, 255);
	palette[2] = qRgba(255, 0, 0, 255);
	palette[255] = qRgba(0, 0, 0, 0);
	return palette;
}

QByteArray paletted_tga_bytes() {
	QByteArray bytes(18, '\0');
	bytes[1] = 1;   // color map present
	bytes[2] = 1;   // uncompressed color-mapped
	bytes[5] = 0;   // color map length 256
	bytes[6] = 1;
	bytes[7] = 24;  // BGR palette entries
	bytes[12] = 1;  // width
	bytes[14] = 1;  // height
	bytes[16] = 8;  // 8-bit indexes
	for (int i = 0; i < 256; ++i) {
		bytes.append(static_cast<char>(i));      // B
		bytes.append(static_cast<char>(255 - i));  // G
		bytes.append(static_cast<char>(i / 2));  // R
	}
	bytes.append(static_cast<char>(0));
	return bytes;
}
}  // namespace

int main() {
	using namespace PakFu::Palettes;

	require(parse_palette_mode("quake1") == PaletteMode::Quake1, "quake1 palette mode did not parse");
	require(parse_palette_mode("embedded") == PaletteMode::Embedded, "embedded palette mode did not parse");

	QImage image(2, 2, QImage::Format_ARGB32);
	image.setPixel(0, 0, qRgba(255, 0, 0, 255));
	image.setPixel(1, 0, qRgba(255, 255, 255, 255));
	image.setPixel(0, 1, qRgba(0, 0, 0, 255));
	image.setPixel(1, 1, qRgba(255, 0, 0, 0));

	RemapOptions remap;
	remap.dither = false;
	remap.alpha_threshold = 127;
	const QImage indexed = remap_to_palette(image, tiny_palette(), remap);
	require(!indexed.isNull(), "palette remap returned a null image");
	require(indexed.format() == QImage::Format_Indexed8, "palette remap did not produce an indexed image");
	require(indexed.constScanLine(0)[0] == 2, "red pixel did not map to protected red index");
	require(indexed.constScanLine(0)[1] == 1, "white pixel did not map to white index");
	require(indexed.constScanLine(1)[1] == 255, "transparent pixel did not map to index 255");

	QVector<QRgb> fullbright_palette = tiny_palette();
	fullbright_palette[3] = qRgba(0, 255, 0, 255);
	fullbright_palette[224] = qRgba(0, 255, 0, 255);
	QImage green(1, 1, QImage::Format_ARGB32);
	green.setPixel(0, 0, qRgba(0, 255, 0, 255));
	const QImage protected_indexed = remap_to_palette(green, fullbright_palette, remap);
	require(!protected_indexed.isNull(), "protected fullbright remap returned a null image");
	require(protected_indexed.constScanLine(0)[0] == 3, "fullbright-protected remap used the reserved index range");

	QVector<QRgb> tga_palette;
	QString tga_error;
	require(extract_embedded_palette_256(paletted_tga_bytes(), "tiny.tga", &tga_palette, &tga_error),
	        "TGA embedded palette extraction failed");
	require(tga_palette.size() == 256, "TGA embedded palette did not contain 256 colors");
	require(qGreen(tga_palette[0]) == 255, "TGA embedded palette channel order is wrong");

	QTemporaryDir temp;
	require(temp.isValid(), "temporary directory could not be created");
	const QString png_path = QDir(temp.path()).filePath("source.png");
	require(image.save(png_path, "PNG"), "source PNG could not be written");

	PakFu::Palettes::PaletteSet palette_set;
	palette_set.quake1 = tiny_palette();
	palette_set.quake1_source = "test palette";

	PakFu::Conversion::AssetConversionOptions options;
	options.output_dir = temp.path();
	options.create_category_subdirs = false;
	options.image_format = "pcx";
	options.palette_target = PaletteMode::Quake1;
	options.image_dither = false;

	PakFu::Conversion::AssetConversionInput input;
	input.display_name = "source.png";
	input.relative_path = "source.png";
	input.source_path = png_path;

	const PakFu::Conversion::AssetConversionResult converted =
	  PakFu::Conversion::convert_asset_file(input, options, palette_set);
	require(converted.ok, converted.error.toLocal8Bit().constData());
	require(QFileInfo::exists(QDir(temp.path()).filePath("source.pcx")), "backend PCX conversion output is missing");

	options.overwrite = false;
	const PakFu::Conversion::AssetConversionResult blocked =
	  PakFu::Conversion::convert_asset_file(input, options, palette_set);
	require(!blocked.ok, "backend conversion ignored overwrite=false for an existing output");
	require(blocked.error.contains("exists", Qt::CaseInsensitive), "overwrite=false did not report an existing output");

	return 0;
}
