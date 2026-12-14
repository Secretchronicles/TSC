module Std
  ##
  # Module: Std::I18n
  #
  # Select translated text using C<TSC.locale>. Both lookups try the full
  # locale, its language before the first underscore, and then C<"en">.

  module I18n
    ##
    # Method: Std::I18n::translate
    #
    #   translate(translations, key, fallback = nil) → a_value
    #
    # Read a key from hashes indexed by locale. Return the fallback if
    # none of the locale candidates contains the key.
    def self.translate(translations, key, fallback = nil)
      locale_candidates.each do |code|
        messages = translations[code]
        return messages[key] if messages && messages.key?(key)
      end
      fallback
    end

    ##
    # Method: Std::I18n::text
    #
    #   text(translations) → a_string
    #
    # Look up a string in a hash indexed by locale. Return an empty string
    # when none of the locale candidates is present.
    #
    #   Std::I18n.text({"en" => "Door open", "fi" => "Ovi on auki"})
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
