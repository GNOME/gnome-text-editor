/* editor-memory.c
 *
 * Copyright 2026 Christian Hergert <christian@sourceandstack.com>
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
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "config.h"

#include "editor-memory-private.h"

#ifdef HAVE_MALLOC_TRIM
# include <gdk/gdk.h>
# include <malloc.h>

static gboolean initialized;
static GSource *trim_source;
static gint64 trim_deadline;
static guint event_signal;
static gulong event_hook;

static void
editor_memory_clear_pending (void)
{
  if (event_hook != 0)
    {
      g_signal_remove_emission_hook (event_signal, event_hook);
      event_hook = 0;
    }

  if (trim_source != NULL)
    {
      g_source_destroy (trim_source);
      g_clear_pointer (&trim_source, g_source_unref);
    }

  trim_deadline = 0;
}

static void
editor_memory_postpone (void)
{
  trim_deadline = g_get_monotonic_time () + 5 * G_USEC_PER_SEC;
  g_source_set_ready_time (trim_source, trim_deadline);
}

static gboolean
editor_memory_event (GSignalInvocationHint *hint,
                     guint                  n_values,
                     const GValue          *values,
                     gpointer               data)
{
  GdkEvent *event;

  g_assert (n_values == 2);

  event = g_value_get_pointer (&values[1]);

  if (gdk_event_get_event_type (event) != GDK_MOTION_NOTIFY ||
      gdk_event_get_time (event) != GDK_CURRENT_TIME)
    editor_memory_postpone ();

  return TRUE;
}

static gboolean
editor_memory_dispatch (GSource     *source,
                        GSourceFunc  callback,
                        gpointer     data)
{
  if (g_source_get_time (source) < trim_deadline)
    {
      g_source_set_ready_time (source, trim_deadline);
      return G_SOURCE_CONTINUE;
    }

  editor_memory_clear_pending ();
  malloc_trim (1 * 1024 * 1024);

  return G_SOURCE_REMOVE;
}

static GSourceFuncs trim_source_funcs = {
  .dispatch = editor_memory_dispatch,
};
#endif

void
_editor_memory_init (void)
{
#ifdef HAVE_MALLOC_TRIM
  g_type_class_unref (g_type_class_ref (GDK_TYPE_SURFACE));
  event_signal = g_signal_lookup ("event", GDK_TYPE_SURFACE);
  initialized = TRUE;
#endif
}

void
_editor_memory_queue_trim (void)
{
#ifdef HAVE_MALLOC_TRIM
  if (!initialized)
    return;

  if (trim_source == NULL)
    {
      trim_source = g_source_new (&trim_source_funcs, sizeof (GSource));
      g_source_set_name (trim_source, "editor-memory");
      g_source_set_priority (trim_source, G_PRIORITY_LOW);
      g_source_attach (trim_source, NULL);
      event_hook = g_signal_add_emission_hook (event_signal,
                                               0,
                                               editor_memory_event,
                                               NULL,
                                               NULL);
    }

  editor_memory_postpone ();
#endif
}

void
_editor_memory_shutdown (void)
{
#ifdef HAVE_MALLOC_TRIM
  initialized = FALSE;
  editor_memory_clear_pending ();
#endif
}
