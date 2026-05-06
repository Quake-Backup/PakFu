#pragma once

#include <QByteArray>
#include <QString>

struct BspDecompileOptions {
	QString mode = "best";  // best, geomonly, entities, hull
	int hull = 0;
};

[[nodiscard]] bool decompile_bsp_to_map_bytes(const QByteArray& bytes,
                                               const QString& file_name,
                                               const BspDecompileOptions& options,
                                               QString* out_map_text,
                                               QString* error = nullptr);

