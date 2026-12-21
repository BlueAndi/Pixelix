/* MIT License
 *
 * Copyright (c) 2019 - 2026 Andreas Merkle <web@blue-andi.de>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/*******************************************************************************
    DESCRIPTION
*******************************************************************************/
/**
 * @file   BackupMeta.h
 * @brief  JSON side file of a res backup and the restore decision
 * @author Andreas Merkle <web@blue-andi.de>
 *
 * @addtogroup HAL
 *
 * @{
 */

#ifndef BACKUP_META_H
#define BACKUP_META_H

/******************************************************************************
 * Compile Switches
 *****************************************************************************/

/******************************************************************************
 * Includes
 *****************************************************************************/
#include <string>

/******************************************************************************
 * Macros
 *****************************************************************************/

/******************************************************************************
 * Types and Classes
 *****************************************************************************/

/**
 * JSON side file of a res backup (\<backup\>.json). It holds the MAC address
 * of the device, the SHA-256 of the backup file and whether the backup holds
 * the stock res. The text is byte identical to the one of backup_meta() in
 * scripts/tc002_res.py, so side files of the install script stay valid.
 */
struct BackupMeta
{
    /** Restore error: the SHA-256 of the backup file differs from the side file. */
    static constexpr const char* RESTORE_CHECKSUM     = "restore-checksum";

    /** Restore error: the backup was taken with Pixelix installed. */
    static constexpr const char* RESTORE_NOT_PRISTINE = "restore-not-pristine";

    /** Restore error: the backup belongs to another device. */
    static constexpr const char* RESTORE_MAC          = "restore-mac";

    std::string                  mac;      /**< MAC address of wlan0 */
    std::string                  sha256;   /**< SHA-256 of the backup file (hex) */
    bool                         pristine; /**< Does the backup hold the stock res? */

    /**
     * Constructs the side file with empty strings and not pristine.
     */
    BackupMeta() :
        mac(),
        sha256(),
        pristine(false)
    {
    }

    /**
     * Create the text of the side file: JSON with an indent of 4, the keys in
     * the order mac, sha256, pristine, a line feed at the end. The MAC is
     * written in lower case.
     *
     * @param[in] mac       MAC address of wlan0
     * @param[in] sha256    SHA-256 of the backup file (hex)
     * @param[in] pristine  Does the backup hold the stock res?
     *
     * @return JSON text
     */
    static std::string serialize(const std::string& mac, const std::string& sha256, bool pristine);

    /**
     * Parse the text of a side file. Only a flat JSON object with string and
     * boolean values is supported. Unknown keys are ignored, missing keys keep
     * their default.
     *
     * @param[in]  json Text of the side file
     * @param[out] out  Parsed side file, only written on success
     *
     * @return If the text is valid, it returns true otherwise false.
     */
    static bool parse(const std::string& json, BackupMeta& out);

    /**
     * Decide if a backup may be written to a device. The checksum is checked
     * first and is never overridable. Unless forced, the backup must be
     * pristine and belong to the device (MAC compared case insensitive).
     *
     * @param[in] meta          Side file of the backup
     * @param[in] deviceMac     MAC address of the device
     * @param[in] sha256OfFile  SHA-256 of the backup file (hex)
     * @param[in] force         Accept a foreign or non-pristine backup
     *
     * @return nullptr if the backup may be restored, otherwise RESTORE_CHECKSUM, RESTORE_NOT_PRISTINE or RESTORE_MAC
     */
    static const char* checkRestore(const BackupMeta& meta, const std::string& deviceMac, const std::string& sha256OfFile, bool force);
};

/******************************************************************************
 * Variables
 *****************************************************************************/

/******************************************************************************
 * Functions
 *****************************************************************************/

#endif /* BACKUP_META_H */

/** @} */
