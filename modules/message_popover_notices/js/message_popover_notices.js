/**
 * @file
 * Remembers that a notice was closed without being confirmed.
 */
(function () {
  'use strict';

  Backdrop.behaviors.messagePopoverNotices = {
    attach: function () {
      document.querySelectorAll('.message-popover-notice:not(.notice-processed)').forEach((el) => {
        el.classList.add('notice-processed');
        // Fired by the close button and by Escape, but not by leaving the page:
        // a notice that was neither confirmed nor closed is shown again.
        el.addEventListener('toggle', (event) => {
          if (event.newState === 'closed') {
            document.cookie = el.getAttribute('data-notice-cookie') +
              '=1; max-age=86400; path=' + Backdrop.settings.basePath + '; SameSite=Lax';
          }
        });
      });
    }
  };
})();
