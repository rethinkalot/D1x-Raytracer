# Discord post for one game's parity release (run by zip-notify.yml when a download zip changes):
#   ## D1x-SLikeNet GL + Raytracer / **New release (build N)** / both zip links / the README's About bullets
# (what each build is: the raytracer and the SLikeNet GL build). RETHINK, 2026-12-05: the post shows these, not
# the update news. The bullets are read from the README, so the post always matches it.
# The same file is in D1x-Raytracer and D2x-Raytracer.
# usage: zip-notes.py <D1|D2> <GL zip url> [<raytracer zip url>]
# With only the GL url (D1x-Raytracer, 2026-12-12) the post is the GL release alone: its link and the README's
# "Latest" entries (their bold titles); the raytracer zip is not announced.
import re, subprocess, sys

def git(*a):
    return subprocess.run(['git'] + list(a), capture_output=True, text=True, encoding='utf-8').stdout

game, gl_url = sys.argv[1:3]
rt_url = sys.argv[3] if len(sys.argv) > 3 else None
readme = git('show', 'HEAD:README.md')

# "## About": its whole text (RETHINK 2026-12-06: the post's "Update news" is exactly the About lines).
# No backticks: Discord would draw them as code boxes.
about, section = [], None
for l in readme.splitlines():
    if l.startswith('## '):
        section = l[3:].strip()
    elif section == 'About' and l.strip() and not l.startswith('---'):
        about.append(l.replace(chr(96), ''))

m = re.search(r'Download \(build ([0-9.]+)\)', readme)
build = (' (build %s)' % m.group(1)) if m else ''
if rt_url is None:
    # GL only: the bold titles of the README's "Latest" section are the update list
    news, section = [], None
    for l in readme.splitlines():
        if l.startswith('## '):
            section = 'Latest' if 'Latest' in l else None
        elif section == 'Latest' and l.startswith('- **'):
            t = re.match(r'- \*\*(.+?)\*\*', l)
            if t:
                news.append('- ' + t.group(1).rstrip('.:').replace(chr(96), ''))
    msg = '\n'.join(['## %sx-Redux GL' % game, '**New %sx-Redux GL Release%s**' % (game, build), '%sx-Redux GL: %s' % (game, gl_url)])
    if news:
        msg += '\n**Update News:**\n' + '\n'.join(news)
    print(msg[:1990])
    sys.exit(0)
msg = '\n'.join(['## %sx-Redux GL + Raytracer' % game, '**New %sx Pairity Release%s**' % (game, build),
                 '%sx-Raytracer: %s' % (game, rt_url), '%sx-Redux GL: %s' % (game, gl_url)])
if about:
    msg += '\n**About:**\n' + '\n'.join(about)
print(msg[:1990])
