module Std
  # Level scripts supply a hash of locale codes to message hashes.
  module I18n
    def self.translate(translations, key, fallback = nil)
      locale_candidates.each do |code|
        messages = translations[code]
        return messages[key] if messages && messages.key?(key)
      end
      fallback
    end

    def self.text(translations)
      locale_candidates.each do |code|
        return translations[code] if translations.key?(code)
      end
      ""
    end

    def self.locale_candidates
      locale = TSC.locale
      language = locale.split("_", 2).first
      [locale, language, "en"].uniq
    end
  end
end
