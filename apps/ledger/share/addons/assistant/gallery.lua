local tr = require('messages')
local companions = require('companions')
local Gallery = {form='gallery', title=tr('Office Assistant')}
local descriptions = {
  tr('Every last cent counts.'),
  tr('A second pair of eyes for your books.'),
  tr('I can sniff out a missing receipt.'),
  tr('Let me shed some light on that.'),
}
local clips = {'WAVE', 'CHECKINGSOMETHING', 'GETWIZARDY', 'PRINT', 'GETARTSY', 'CONGRATULATE'}

function Gallery:init()
  self.index=companions.current()
  self.clip=1
end

function Gallery:data()
  return {
    values={character=companions[self.index],description=descriptions[self.index]},
    sprites={preview={path=companions.model(self.index),clip=clips[self.clip]}},
  }
end

function Gallery:back()
  self.index=(self.index-2)%#companions+1
  self.clip=1
end

function Gallery:next()
  self.index=self.index%#companions+1
  self.clip=1
end

function Gallery:play()
  self.clip=self.clip%#clips+1
end

function Gallery:accept()
  self.app.close(self.index)
end

return Gallery
