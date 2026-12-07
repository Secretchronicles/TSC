module Std
  ##
  # Module: Std::Particles
  #
  # Short-lived particle effects for level scripts. Pass world coordinates
  # in pixels. The animation manager removes the emitters after the last
  # particle fades.
  module Particles
    ##
    # Method: Std::Particles::smoke
    #
    #   smoke(x, y)
    #
    # Release a puff of rising smoke at the given point.
    def self.smoke(x, y)
      emitter = ParticleEmitter.new(x, y)
      emitter.image_filename = "animation/particles/smoke_grey_big.png"
      emitter.quota = 6
      emitter.scale = 0.6
      emitter.speed = 1.4
      emitter.gravity_y = -0.08
      emitter.time_to_live = 0.9
      emitter.z = 0.11
      emitter.emit
    end

    ##
    # Method: Std::Particles::sparkles
    #
    #   sparkles(x, y)
    #
    # Send a brief burst of light particles out from the given point.
    def self.sparkles(x, y)
      emitter = ParticleEmitter.new(x, y)
      emitter.image_filename = "animation/particles/light.png"
      emitter.quota = 10
      emitter.scale = 0.35
      emitter.speed = 3.2
      emitter.time_to_live = 0.45
      emitter.z = 0.11
      emitter.emit
    end
  end
end
