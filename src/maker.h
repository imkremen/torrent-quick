#pragma once

#include <QString>

/**
 * Makes a torrent file in a program of its own, as set_piece_hashes() of libtorrent 2.1.3 leaves threads behind
 * on Windows that use freed memory. The program just ends when the file is there, and to end it is also how one stops it.
 */
namespace Maker
{
    /** What the other program is started with, before the job. */
    inline const QString option = QStringLiteral("--make-torrent");

    /**
     * The whole of the other program; does not return. The job is JSON in base64: path, file, format (0 v1, 1 v2, 2 both),
     * pieceSize, private, dotfiles, trackers, webSeeds, comment, source.
     * Lines come back: "progress 12", "done" with file and folder in base64, or "failed" and why, in base64.
     */
    [[noreturn]] void run(const QString &job);
}
