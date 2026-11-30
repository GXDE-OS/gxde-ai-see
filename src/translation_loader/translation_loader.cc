/*
* Copyright (C) CharOfString <root@charofstring.cc>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 * -----------------------------------------------------------------------------
 * Adapted from GXDE Mail, originally from GXDE Roller.
 * Source: https://github.com/GXDE-OS/gxde-mail
 */

#include "src/translation_loader/translation_loader.h"

#include <QApplication>
#include <QDebug>
#include <QFile>
#include <QLocale>
#include <QStyleHints>
#include <QVariant>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTextStream>



namespace gxde {
namespace see {

namespace {

bool ReadTranslations(QIODevice& device, QSettings::SettingsMap& settings) {
  QTextStream stream(&device);
  QString message;
  while (!stream.atEnd()) {
    const QString line = stream.readLine().trimmed();
    if (line.isEmpty() || line.startsWith(';') || line.startsWith('#'))
      continue;
    if (line.startsWith('[') && line.endsWith(']')) {
      const QString encoded = line.mid(1, line.size() - 2);
      message.clear();
      for (qsizetype index = 0; index < encoded.size(); ++index) {
        QChar character = encoded.at(index);
        if (character == QLatin1Char('\\') && index + 1 < encoded.size()) {
          character = encoded.at(++index);
          if (character == QLatin1Char('n'))
            character = QLatin1Char('\n');
          else if (character == QLatin1Char('r'))
            character = QLatin1Char('\r');
          else if (character != QLatin1Char('\\'))
            return false;
        }
        message.append(character);
      }
      continue;
    }
    const qsizetype separator = line.indexOf('=');
    if (message.isEmpty() || separator < 1)
      return false;
    const QString language = line.left(separator).trimmed();
    const QByteArray value = line.mid(separator + 1).trimmed().toUtf8();
    const QJsonDocument parsed = QJsonDocument::fromJson("[" + value + "]");
    if (!parsed.isArray() || parsed.array().size() != 1 || !parsed.array().first().isString())
      return false;
    settings.insert(message + '/' + language, parsed.array().first().toString());
  }
  return true;
}

}  // namespace

QSettings::Format TranslationLoader::SettingsFormat() {
  // QSettings' built-in INI parser decodes percent escapes in message keys.
  // This reader preserves human-readable UTF-8 keys and literal %1 arguments.
  static const auto format = QSettings::registerFormat("conf", ReadTranslations, nullptr);
  return format;
}

TranslationLoader::TranslationLoader(const QString& file,
                                     const LanguageType& fallback_lng) {
  if (!QFile::exists(file))
    qWarning() << "Translation file is missing:" << file;
  fallback_lng_ = fallback_lng;
  translation_ = new QSettings(file, SettingsFormat(), this);

  RecordCurrentLanguage(QLocale());
}

QString TranslationLoader::GetLocaleSuffix(const LanguageType& type) {
  switch (type) {
    case LanguageType::kArSa:
      return "ar_sa";

    case LanguageType::kEnUs:
      return "en_us";

    case LanguageType::kEsEs:
      return "es_es";

    case LanguageType::kFrFr:
      return "fr_fr";

    case LanguageType::kJaJp:
      return "ja_jp";

    case LanguageType::kKoKr:
      return "ko_kr";

    case LanguageType::kRuRu:
      return "ru_ru";

    case LanguageType::kZhCn:
      return "zh_cn";

    case LanguageType::kZhHk:
      return "zh_hk";

    default:
      return "en_us";
  }
}

QString TranslationLoader::GetLocaleDisplayName(const LanguageType& type) {
  switch (type) {
    case LanguageType::kArSa:
      return "العربية (المملكة العربية السعودية)";

    case LanguageType::kEnUs:
      return "English (United States)";

    case LanguageType::kEsEs:
      return "Español (España)";

    case LanguageType::kFrFr:
      return "Français (France)";

    case LanguageType::kJaJp:
      return "日本語（日本）";

    case LanguageType::kKoKr:
      return "한국어 (대한민국)";

    case LanguageType::kRuRu:
      return "Русский (Россия)";

    case LanguageType::kZhCn:
      return "简体中文（中国）";

    case LanguageType::kZhHk:
      return "繁體中文（香港）";

    default:
      return "English (United States)";
  }
}

void TranslationLoader::RecordCurrentLanguage(const QLocale& locale) {

  switch (locale.language()) {
    case QLocale::Arabic:
      current_lng_ = LanguageType::kArSa;
      break;

    case QLocale::English:
      current_lng_ = LanguageType::kEnUs;
      break;

    case QLocale::Spanish:
      current_lng_ = LanguageType::kEsEs;
      break;

    case QLocale::French:
      current_lng_ = LanguageType::kFrFr;
      break;

    case QLocale::Japanese:
      current_lng_ = LanguageType::kJaJp;
      break;

    case QLocale::Korean:
      current_lng_ = LanguageType::kKoKr;
      break;

    case QLocale::Russian:
      current_lng_ = LanguageType::kRuRu;
      break;

    case QLocale::Chinese:
      current_lng_ = locale.script() == QLocale::TraditionalChineseScript
                         ? LanguageType::kZhHk
                         : LanguageType::kZhCn;
      break;

    default:
      current_lng_ = fallback_lng_;
      return;
  }
}

std::optional<QString> TranslationLoader::FindTranslation(
    const QString& message, const LanguageType& lng) const {
  if (translation_ == nullptr || message.isEmpty()) {
    return std::nullopt;
  }

  QString search_path = "/" + message + "/" + GetLocaleSuffix(lng);
  QVariant result = translation_->value(search_path);
  if (!result.isValid()) {
    return std::nullopt;
  }
  return result.toString();
}

QString TranslationLoader::GetTranslation(const QString& message) {
  if (translation_ == nullptr) {
    return message;
  }

  if (auto result = FindTranslation(message, current_lng_)) {
    return *result;
  }
  if (auto result = FindTranslation(message, fallback_lng_)) {
    return *result;
  }
  return message;
}

QString TranslationLoader::translate(const char* /*context*/,
                                     const char* source_text,
                                     const char* /*disambiguation*/,
                                     int /*n*/) const {
  const QString message = QString::fromUtf8(source_text);
  if (auto result = FindTranslation(message, current_lng_)) {
    return *result;
  }
  if (auto result = FindTranslation(message, fallback_lng_)) {
    return *result;
  }
  return {};
}

bool TranslationLoader::isEmpty() const { return translation_ == nullptr; }

QString TranslationLoader::Tr(const QString& message) {
  return GetTranslation(message);
}

}  // namespace see
}  // namespace gxde
