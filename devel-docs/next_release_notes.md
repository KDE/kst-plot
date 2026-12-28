# Notes for the next release

Changes since 3.3.0 that users must know about, for the release page and the web site's news
(`release.md`, step 10). Add to it with the change; empty it after the release.

## New

- **Local fits**: fit only the part of a curve that a plot shows. Zoom to it, right-click the plot
  and choose *Create Local Fit*. The curve of the fit can have any number of points and go past the
  fitted range. *Move Local Fit Here* moves a fit, or all those in tied plots, to the range shown
  now. See "Local Fits" in the handbook.
- Data-object plugins (fits, filters and others) built outside kst must be built again.

## Changed results

- **Weighted exponential, Gaussian and Lorentzian fits: weights are now 1/σ²**, as in the other
  weighted fits. They were taken as 1/σ, which was wrong. Existing sessions and scripts that use
  weights of 1/σ must square them.
- **`chi^2/nu` of the exponential, Gaussian and Lorentzian fits**, weighted or not, is now chi
  squared per degree of freedom, about 1 for a good fit with the right weights. It was the square
  root of chi squared.
- **The weighted Lorentzian fit works.** It nearly always failed. It now fits the same function as
  the unweighted one, with an offset. Its parameters are `Amplitude`, `x_o`, `Half Width` and
  `Offset`, instead of `Mean`, `Half-width` (which was the full width) and `Scale`.
- **Equations with an unknown function or name, or the wrong number of arguments**: a script that
  makes one now gets an error. Before, the unknown part was silently 0. Sessions with such an
  equation still open; its value is NaN, and the log says what is wrong.
- **Sinusoid fits with harmonics**: the parameters of the harmonics now have names of their own.
- **Auto and cross correlation, convolve and deconvolve** treated the highest frequency wrongly, so
  all their results were slightly off. Convolve and deconvolve also dropped or repeated the last
  sample of responses of some lengths.

## Removed

- **Event monitors** (*Create > Event Monitor*). They missed new data in vectors that "count from
  end", and their e-mail, ELOG and KstScript settings never did anything in Kst 2 or 3. Use a script
  instead: see "Watching live data" in the handbook. Sessions that contain an event monitor still
  open, and scripts that make one still run, but it does nothing; the log says so.

## Fixes

- The `--ascii...` command line options work for files given by a relative name. They were ignored
  without the full path.
- Sessions made from a data file given by a relative name, such as `kst data.txt`, are saved with the
  right path. If the session was saved in another directory, kst could not find the file afterwards.
- Skipping a missing data file when opening a session no longer crashes if a fit, filter or other
  plugin used it. What needs the file is left out, and the rest opens. This includes sessions with
  spectra, histograms and equations, which did not open at all.
- Choosing another file for a missing one no longer changes the short names of its strings.
- Interpolation plugins no longer crash when X' goes outside the range of X; the result there is NaN.
- The shortcuts of Back and Forward 1/5th Screen are no longer swapped.
- The dialogs for new filters and fits show the name of the selected plugin.
- The covariance matrix of the unweighted exponential fit, and of the unweighted Gaussian fit with a
  fixed offset, was stored with its elements in the wrong places.
- Interpolation plugins no longer ask for one more point than they need: linear works with two.
- The scalars of a fit's parameters keep their short names (such as X95) when a session is saved and
  opened again. They could be renumbered. Sessions saved by older versions may still be, once.
- The dialog for an existing filter or fit no longer offers to change it to another plugin, which
  could not work.
- Memory that a fit, filter or other plugin used to fill the gaps (NaNs) in a vector is now freed with
  the vector.
- Kst no longer crashes after a new session is started, or another one opened, while edit dialogs, the
  data wizard or the scalar, string and matrix viewers are open. They are now closed with the old
  session. Changes not yet applied in them are dropped, as they are on quitting.
