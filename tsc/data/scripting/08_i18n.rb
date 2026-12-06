module Std
  # Level scripts supply a hash of locale codes to message hashes.
  module I18n
    def self.translate(translations, key, fallback = nil)
      locale = TSC.locale
      language = locale.split("_", 2).first
      [locale, language, "en"].uniq.each do |code|
        messages = translations[code]
        return messages[key] if messages && messages.key?(key)
      end
      fallback
    end
  end
end
