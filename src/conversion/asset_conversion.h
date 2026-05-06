#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

#include "archive/archive.h"
#include "formats/game_palette.h"

namespace PakFu::Conversion {

enum class AssetCategory {
	Image = 0,
	Video,
	Archive,
	Model,
	Sound,
	Map,
	Text,
	Other,
};

enum class ConvertKind {
	Auto = 0,
	Image,
	Sound,
	Video,
	Map,
	Archive,
	Model,
	Text,
	Other,
};

struct AssetConversionOptions {
	QString output_dir;
	bool create_category_subdirs = true;
	bool preserve_selection_layout = true;
	bool overwrite = true;

	ConvertKind kind = ConvertKind::Auto;
	QString requested_format;

	QString image_format = "png";
	int image_quality = 90;
	int image_compression = 6;
	Palettes::PaletteMode palette_source = Palettes::PaletteMode::Auto;
	Palettes::PaletteMode palette_target = Palettes::PaletteMode::Auto;
	bool image_dither = true;
	int image_alpha_threshold = 127;
	bool image_embed_palette = true;
	int image_mip_level = 0;
	bool image_all_mips = false;

	QString video_mode = "frames_png";
	int video_quality = 90;
	int video_frame_step = 1;
	bool video_export_audio = true;

	QString archive_mode = "extract";
	QString model_mode = "obj";
	QString sound_mode = "wav";

	QString map_mode = "decompile";
	int map_preview_size = 1024;
	QString bsp_decompile_mode = "best";
	int bsp_hull = 0;

	QString text_mode = "utf8";
	QString text_newlines = "preserve";
	bool copy_other = true;
};

struct AssetConversionInput {
	QString display_name;
	QString relative_path;
	QString source_path;
	QByteArray bytes;
};

struct AssetConversionResult {
	bool ok = false;
	bool skipped = false;
	QStringList output_paths;
	QString message;
	QString error;
};

struct DoomMapGroup {
	QString marker;
	int marker_index = -1;
	QVector<int> lump_indexes;
};

[[nodiscard]] QString file_ext_lower(const QString& name);
[[nodiscard]] QString change_file_extension(const QString& path, const QString& new_ext);
[[nodiscard]] AssetCategory classify_file_name(const QString& file_name);
[[nodiscard]] QString category_folder_name(AssetCategory category);
[[nodiscard]] ConvertKind parse_convert_kind(const QString& text, ConvertKind fallback = ConvertKind::Auto);
[[nodiscard]] bool category_matches_kind(AssetCategory category, ConvertKind kind);
[[nodiscard]] bool looks_like_text(const QByteArray& bytes);

[[nodiscard]] AssetConversionResult convert_asset_file(const AssetConversionInput& input,
                                                       const AssetConversionOptions& options,
                                                       const Palettes::PaletteSet& palettes = {});

[[nodiscard]] QVector<DoomMapGroup> discover_doom_map_groups(const Archive& archive);
[[nodiscard]] AssetConversionResult convert_doom_map_group(const Archive& archive,
                                                           const DoomMapGroup& group,
                                                           const QString& output_dir,
                                                           bool overwrite = true);

[[nodiscard]] bool write_bytes_file(const QString& path,
                                    const QByteArray& bytes,
                                    QString* error = nullptr,
                                    bool overwrite = true);
[[nodiscard]] bool copy_file_stream(const QString& source_path,
                                    const QString& dest_path,
                                    QString* error = nullptr,
                                    bool overwrite = true);
[[nodiscard]] QByteArray normalize_text_bytes(const QByteArray& in, const QString& newline_mode);

}  // namespace PakFu::Conversion
